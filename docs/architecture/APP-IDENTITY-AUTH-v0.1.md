# HyperApps App Identity and HAIP Authentication v0.1

**Status:** Design baseline; implementation pending  
**Applies to:** Runtime Daemon, Native HAR clients, MiniApp host adapter, future LVGL adapter

## Related implementation contract

For the shared-UID Linux/Buildroot profile, see [Linux Launch Broker and Channel Binding v0.1](LINUX-LAUNCH-BROKER-v0.1.md) and its [Broker Control Protocol v0.1](BROKER-CONTROL-PROTOCOL-v0.1.md). Together they specify the trusted broker, protected control channel, descriptor handoff, launch-instance lifecycle, and fail-closed behavior.

## 1. Security objective

The Runtime must derive the caller identity from a trusted installation/launch boundary. A client-supplied `app_id` is only a claim and must never establish identity. Every service permission check uses the identity bound to the authenticated HAIP session.

The current Linux connection manager correctly fails closed when its identity resolver cannot map a peer. Do not replace that behavior with an allow-all resolver, a hard-coded app ID, or a direct trust of the HAIP hello field.

## 2. Threat and deployment profiles

### Profile A — distinct OS identity (preferred)

Where the OS supports it, each installed Native HAR app runs under a distinct UID (or an equivalent kernel-enforced identity). The installer maintains a protected mapping from UID/GID and approved executable/package identity to the Runtime app ID. The daemon obtains peer credentials from the accepted Unix socket and resolves only an unambiguous installed mapping.

A PID-only mapping is insufficient unless the launcher verifies the executable identity and controls the process lifecycle. PID reuse and process replacement must be considered.

### Profile B — shared OS identity (embedded fallback)

Some Buildroot devices run all apps under one UID. In this profile, SO_PEERCRED alone cannot distinguish apps. The daemon must not infer an app identity from UID, PID, socket path, or the hello claim alone.

Use a trusted launch broker/host boundary:
1. The installer registers an app package and its permissions with Runtime.
2. A trusted launcher verifies the installed package and starts the app.
3. The launcher establishes or delegates a client channel to Runtime in a way that binds the channel to the verified launch instance (for example, by passing an already-connected socket descriptor over a protected local control channel).
4. Runtime records the app identity against that broker-created channel and rejects client attempts to substitute another identity.

If a platform cannot provide a trustworthy launch boundary, Native HAR app authentication remains unavailable on that platform. Keep the daemon fail-closed; do not silently downgrade.

A per-app secret challenge-response may be used only when secret provisioning and isolation are genuinely enforced. A mode-0600 file is not app isolation when all apps share the same UID. Never claim that such a file protects one app from another same-UID app.

## 3. HAIP handshake requirements

The current hello/welcome session gate is a protocol state check, not peer authentication. A future authenticated handshake must satisfy all of the following:

- Bind the server-side identity to trusted installer/launcher evidence before accepting service requests.
- Use a fresh CSPRNG challenge per connection; fail closed if secure randomness is unavailable.
- If challenge-response is selected, use a maintained HMAC-SHA-256 implementation, a provisioned per-app secret, protocol/version domain separation, and constant-time tag comparison.
- Bind the proof to the challenge, app ID, protocol version, and connection context.
- Reject replayed, stale, malformed, cross-app, and cross-session proofs.
- Never send the app secret over HAIP; never log proofs, secrets, cookies, or tokens.
- Generate a fresh unpredictable session ID and bind all subsequent frames to it.
- Rate-limit failed handshakes and bound pending unauthenticated connections.

Do not implement custom cryptographic primitives in the HAIP parser. CryptoKit/platform crypto must provide the primitives.

## 4. MiniApp and LVGL adapters

MiniApp and LVGL are frontends, not security authorities. A frontend adapter may act as a trusted host for a collection of UI apps only if Runtime authorizes the host identity and the adapter obtains app-scoped capabilities from a trusted installer/registry. A JavaScript-visible app ID or UI route is not proof of identity.

The adapter must not expose a generic method that lets untrusted app code choose an arbitrary Runtime app ID. App-scoped handles/capabilities must be unforgeable within the adapter boundary and checked by Runtime where they cross the process boundary.

## 5. Authorization and service routing

After authentication:
- Resolve the service ID and API version from the Runtime service registry.
- Check the authenticated app's manifest grants for every request and every operation.
- Pass the authenticated app ID to service invocation; ignore any caller identity embedded in request JSON.
- Deny by default for unknown services, methods, permissions, or malformed requests.
- Bind file handles, credential handles, and other opaque resources to both app identity and session; revoke them on disconnect.
- Keep service callbacks on the daemon owner thread unless a service explicitly declares a bounded worker execution model.

## 6. Implementation sequence

1. Define the installer registry and trusted launch-broker contract, including package verification and revocation.
2. Implement Linux identity resolver for Profile A and tests for UID/GID mapping ambiguity, unknown peers, and PID reuse.
3. Implement the Profile B broker channel and descriptor handoff; test that same-UID clients cannot claim another app.
4. Add authenticated HAIP handshake and replay/failure tests using the approved crypto backend.
5. Add manifest permission lookup and deny-by-default service routing.
6. Only then register privileged services such as `runtime.files`, `runtime.net`, and `runtime.credentials`.

## 7. Acceptance tests

- Unknown peers and ambiguous UID mappings are rejected.
- A client cannot authenticate as another app by changing its hello `app_id`.
- Same-UID apps cannot impersonate each other through client-controlled fields or files.
- Replayed/stale challenges and cross-session proofs are rejected.
- Missing CSPRNG or crypto backend causes authentication to fail closed.
- Revoked/uninstalled apps cannot establish new sessions.
- Permission denial occurs server-side for every protected method.
- Disconnect revokes session-bound handles and pending requests.

## Current registry implementation boundary

The initial `ha_app_registry` Core API is an in-memory, caller-owned registry intended for installer/daemon integration. It validates app identifiers and fixed-size SHA-256 digest strings, supports enabled/revoked state, and resolves only a unique enabled UID/GID mapping. If multiple enabled apps share the same UID/GID, resolution returns `HA_ERR_PERMISSION` rather than guessing. This API does not persist records, verify package bytes, authenticate the installer, or solve shared-UID identity by itself. Those guarantees must be supplied by the protected installer/launch-broker integration before the registry is treated as security-authoritative. Stage 1 adds a protected file loader (`ha_app_registry_load_file`, see [App Registry File Format v0.1](APP-REGISTRY-FORMAT-v0.1.md)) that validates an installer-owned file's schema, owner, mode, file type, symlinks and size; it is not yet wired into the Daemon.
