# HyperApps Linux Launch Broker and Channel Binding v0.1

**Status:** Implementation contract proposal  
**Scope:** Linux/Buildroot daemon mode; shared-UID deployments  
**Related:** `APP-IDENTITY-AUTH-v0.1.md`, `BROKER-CONTROL-PROTOCOL-v0.1.md`

## 1. Goal

Bind a Runtime client connection to an app instance that the trusted installer/launcher actually started. The app must not be able to choose or replace the identity used for authorization.

This design does not treat a client-provided app ID, PID, executable path, or secret file readable by same-UID apps as proof.

## 2. Components and trust

- **Installer:** verifies the HAR package, assigns the stable app ID, validates its manifest, and writes the protected app registry.
- **Launch broker:** trusted Runtime-owned process or daemon subsystem. It reads the registry, starts the app, and owns the app-to-channel binding.
- **Runtime Daemon:** accepts only channels created or delegated by the broker and stores the resolved app ID in server-side connection state.
- **App process:** receives a connected client socket descriptor from the broker. It may send HAIP frames but cannot change the server-side identity attached to that socket.

The broker and registry must be protected from ordinary app writes. If all processes share a UID and the platform cannot protect the broker/registry from those processes, this profile is not secure and must remain disabled.

## 3. Preferred descriptor handoff

1. The broker resolves the app ID from the verified installation record; it does not accept an app ID supplied by the app process.
2. The broker creates a socket pair for the app's Runtime channel.
3. The broker registers the server-side endpoint with the daemon over a broker-only control channel. The registration includes the broker-resolved app ID and a fresh launch-instance nonce.
4. The daemon validates that the control-channel peer is the trusted broker, then binds the received server endpoint to that app ID and launch instance.
5. The broker passes only the app-side endpoint to the launched process using an inherited descriptor or a protected descriptor-passing operation.
6. The app performs the normal HAIP protocol on that descriptor. The hello app ID, if retained for diagnostics/compatibility, must match the server-side binding and is never authoritative.
7. On process exit, failed launch, uninstall, or revocation, the broker closes/revokes the channel and the daemon invalidates all session-bound handles.

On Linux, descriptor passing can use a Unix-domain control socket with `SCM_RIGHTS`. The broker control socket must be inaccessible to ordinary apps (for example, in a root-owned directory with restrictive permissions), and the daemon must verify its peer credentials. The exact ownership model must be adapted to the device's privilege model.

## 4. Launch-instance binding

The broker must prevent stale or cross-launch channel reuse:

- Generate a fresh launch-instance nonce using the OS CSPRNG.
- Associate it with the server-side channel, app ID, and child process lifecycle.
- Never accept a nonce as identity evidence unless it arrives over the authenticated broker control channel.
- Revoke the binding when the child exits or the broker reports termination.
- Do not use PID alone as a durable identity; PIDs are reusable.
- Do not allow a process to request a channel for an arbitrary app ID.

A nonce is a correlation and freshness value, not a replacement for authenticating the broker.

## 5. Direct UID mapping profile

Where apps have distinct OS UIDs, the daemon may resolve identity from kernel peer credentials only if the protected installer registry maps the peer UID unambiguously to one installed app (or to an explicitly defined app execution identity). Unknown and ambiguous mappings are rejected. Executable verification and process lifecycle binding are required if multiple apps can run under one UID.

## 6. Failure behavior

Fail closed if any of the following occurs:

- Broker control peer cannot be authenticated.
- Descriptor registration is missing, duplicated, stale, or inconsistent.
- App is not installed, has been revoked, or is not allowed to launch.
- The launch instance exits before session establishment.
- Registry permissions or integrity checks fail.
- Secure random generation fails.

No fallback to trusting the HAIP hello field, socket pathname, PID alone, or a same-UID-readable per-app secret.

## 7. Minimal implementation milestones

1. Define a protected registry record: app ID, package digest, manifest digest, enabled/revoked state, and launch policy.
2. Add broker-only control socket and peer-credential verification.
3. Add descriptor registration and server-side channel binding.
4. Add process lifecycle revocation.
5. Test same-UID impersonation, stale descriptors, duplicate registration, broker restart, app exit, uninstall, and revoked-app launch.
6. Add authenticated HAIP handshake only if needed beyond the trusted channel binding; do not add a second cryptographic protocol without a concrete threat-model reason.

## 8. Security note

A connected descriptor proves channel provenance only when the descriptor was delivered through a protected broker path. It does not by itself protect against a compromised broker, root, or another process that can access the broker's control socket. The platform security boundary must be documented honestly.

## 9. Control protocol baseline

The fixed registration record, ancillary descriptor rules, broker identity policy, lifecycle messages, and acceptance tests are specified in [Broker Control Protocol v0.1](BROKER-CONTROL-PROTOCOL-v0.1.md). The Linux adapter now provides an abstract-namespace SOCK_SEQPACKET listener, peer-credential-checked accept, and a bounded registration receiver that validates exactly one connected AF_UNIX stream descriptor. It rejects unexpected ancillary messages and closes received descriptors on rejected packets. These primitives authenticate only the kernel-reported peer UID/GID; they do not prove that the peer followed the trusted installer/launch workflow.

## 10. Initial connection-manager integration boundary

The Linux HAIP connection manager now exposes
`haip_connection_manager_adopt_broker_channel()`. It can attach an already
connected, broker-provisioned endpoint to a free server-side connection slot
and bind that slot to the trusted app ID supplied by its caller. The manager
takes ownership of the descriptor only when the call succeeds.

This is deliberately a narrow integration seam, **not a complete Launch Broker**.
The caller must authenticate the broker control channel, verify the install
record and launch policy, and obtain the descriptor through the protected
handoff before invoking the API. The API itself does not authenticate the
caller, verify package bytes, receive `SCM_RIGHTS`, or monitor child-process
exit. Until those host-side pieces are implemented, the daemon must not expose
this function to ordinary app clients or use it as a substitute for broker
authentication.

The connection-manager unit test covers adoption of a pre-provisioned socket
pair and confirms that the server-side slot retains the caller-supplied trusted
identity. It is a plumbing test, not a security test of the broker control
channel.

## 11. Launch lifecycle registry implementation boundary

The core now provides a caller-owned, fixed-capacity launch registry. A trusted
host may record an app ID, child PID, nonzero launch nonce, and Broker connection
epoch only **after** authenticating the Broker launch request and checking the
installer-backed app policy. The registration matcher compares all four values,
allows a channel registration only once, and returns the registry-owned trusted
app ID. Hosts can revoke all records for a reaped child PID or a disconnected
Broker epoch.

The registry does not generate nonces, authenticate the Broker, verify package
digests, prove that a PID belongs to a particular executable, or monitor child
exit itself. The process-supervisor owner must call PID revocation when a child
is reaped; the control-connection owner must revoke the epoch on disconnect.
Until those call sites and installer-backed launch policy exist, this is a
lifecycle primitive, not an enabled end-to-end Broker.

## 12. OS randomness and process-exit notification

The Linux platform layer now exposes `ha_secure_random_bytes()`. It uses
`getrandom()` and falls back to an exact-read `/dev/urandom` path only when
the syscall is unavailable or denied by the platform policy. Any other failure,
short read, or device-open failure is returned as an error; there is no
predictable or weak fallback. Hosts should use this API to create launch
nonces and must not proceed with a launch binding if nonce generation fails.

The Linux process supervisor also exposes an owner-thread exit callback. It is
invoked synchronously by `ha_process_supervisor_poll()` after a child is
reaped (including the ECHILD reconciliation path), with the original PID.
A host can use that callback to revoke the matching launch-registry records.
The callback must be short and non-blocking. Broker epoch revocation remains
the responsibility of the control-connection owner on disconnect.

These pieces provide reusable primitives and a tested callback seam; they do
not yet instantiate the full daemon-owned Broker, connect Broker disconnect
events, or authorize app launches from a protected package registry.


## 13. Connection-manager launch binding and revocation

Broker-adopted connection slots can now retain the verified launch tuple
(app ID, child PID, launch nonce, and Broker epoch) through
`haip_connection_manager_adopt_broker_launch_channel()`. The connection
manager exposes two owner-thread revocation operations:
`haip_connection_manager_revoke_broker_epoch()` closes every channel from a
disconnected Broker epoch, while
`haip_connection_manager_revoke_broker_child()` closes channels belonging to
a reaped child PID. Closing a slot also clears the stored launch metadata and
session state.

The older `haip_connection_manager_adopt_broker_channel()` remains as a
compatibility plumbing API but creates an untracked broker channel; it must not
be used by a security-enabled Broker integration. These APIs provide the
connection-side revocation seam. The daemon still needs to own the authenticated
Broker control connection and call epoch revocation on disconnect, and wire the
process-supervisor exit callback to child revocation. This does not enable
Broker mode by itself.
