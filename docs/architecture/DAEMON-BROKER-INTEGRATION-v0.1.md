# Daemon-Owned Launch Broker Integration Plan v0.1

**Status:** Design plan; no daemon Broker wiring is enabled by this document  
**Target branch:** `fix/embedded-linux-compat`  
**Related:** `LINUX-LAUNCH-BROKER-v0.1.md`, `BROKER-CONTROL-PROTOCOL-v0.1.md`, `APP-IDENTITY-AUTH-v0.1.md`

## 1. Purpose and non-goals

This plan defines the next integration boundary between the Linux Runtime Daemon, the Launch Broker control transport, the launch registry, the process supervisor, and the HAIP connection manager.

It does **not** enable Broker mode, create an installer, define a package format, or claim that a protected app registry already exists. The current daemon remains fail-closed: its in-memory app registry is empty and ordinary clients are rejected until a trusted registry-loading path is implemented.

The integration must preserve the existing single-owner-thread model. No Broker, process-supervisor, launch-registry, or connection-manager state may be mutated from signal handlers or worker threads.

## 2. Findings in the current code

The following are directly reflected in the current implementation:

1. `src/daemon/main.c` initializes an empty `ha_app_registry_t`; it has no protected registry loader, Broker listener, process supervisor, or launch registry.
2. The daemon currently blocks in `haip_connection_manager_poll_once(..., 250)`. This poller owns its own `poll()` call and does not include Broker control descriptors or process lifecycle descriptors.
3. `haip_connection_manager_adopt_broker_channel()` attaches a descriptor to a free slot and stores a trusted app ID, but does not retain a launch nonce, Broker epoch, PID, or launch-registry reference in the slot.
4. The connection manager has only a public close-all operation. Its internal slot-close routine is private, and peer EOF/error closes a slot without a daemon lifecycle callback.
5. The launch registry now exposes `begin_match()`, `commit_match()`, and `abort_match()`: a matching launch can be reserved, then committed only after descriptor adoption succeeds, or aborted on adoption failure. The compatibility `match()` helper still performs begin+commit immediately. The registry provides PID and epoch revocation, but no slot association or channel-close operation.
6. `ha_process_supervisor_poll()` invokes an owner-thread callback after reaping, but the callback receives only the PID.
7. The Broker transport primitives authenticate the accepted control peer's kernel UID/GID against caller-supplied policy and reject a Broker UID equal to the ordinary-app UID. They do not authenticate the daemon's configuration or load installer records.

These are integration gaps, not reasons to weaken the existing identity checks.

## 3. Required trust configuration

Broker mode is disabled unless all of the following are true:

- The deployment config supplies an explicit Broker UID and GID.
- The Broker execution identity is distinct from every ordinary app execution identity and cannot be assumed by an app.
- The daemon's Broker control listener is not treated as private merely because its abstract socket name is hard to guess. Peer credentials are checked on every accepted control connection.
- The app registry is loaded from an installer-owned, non-app-writable location. The loader validates file type, owner, permissions, bounded size, record format, duplicate IDs, digest format, and policy version. Symlink and path traversal behavior must fail closed.
- The daemon refuses Broker startup if the trusted identity or protected registry cannot be established.
- A configuration value supplied by a connecting app is never used as the source of Broker UID, app ID, package path, PID, nonce, or permissions.

A JSON file in an app-writable directory, a same-UID secret, an app-supplied app ID, or a PID alone is not an acceptable trust anchor.

## 4. Ownership and event-loop model

All state below is owned by the daemon main thread:

- Broker control listener and accepted control FD.
- Current Broker epoch and connection state.
- `ha_launch_registry_t` and its caller-owned storage.
- `ha_process_supervisor_t` and its caller-owned slots.
- HAIP connection manager and the mapping from HAIP slot to launch tuple.
- App-registry policy snapshot used for each launch.

The signal handler continues to do only one operation: set the stop flag.

### Poll integration prerequisite

Do not call a blocking Broker poll and then a blocking connection-manager poll sequentially. That would create unbounded or multiplied response latency and make shutdown behavior harder to reason about.

Before daemon wiring, introduce one owner-thread event-loop integration that can wait on:
- Broker listening FD;
- active Broker control FD;
- ordinary HAIP listener, if that deployment profile enables it;
- active HAIP client FDs;
- bounded timeout needed for process reaping and service idle collection.

Preferred implementation: expose connection-manager poll descriptors or refactor the daemon to own the combined `pollfd` set, while keeping frame processing and all callbacks on the same thread. A temporary bounded polling loop is acceptable only if its maximum service and revocation latency is documented and tested. Do not create a second thread for Broker state.

## 5. Broker connection and epoch lifecycle

1. Daemon starts with Broker mode disabled.
2. Daemon validates the protected registry and configured Broker identity.
3. Daemon opens the abstract control listener. A bind conflict is a startup failure; do not unlink or attempt to steal an abstract socket.
4. On accept, authenticate peer UID/GID before reading any registration.
5. Generate a fresh, nonzero 64-bit Broker epoch from `ha_secure_random_bytes()`. If random generation fails, close the control FD and reject the Broker connection.
6. Permit one active Broker control connection in v0.1. A second connection is rejected unless an explicit replacement protocol is designed.
7. Every launch entry is recorded against this epoch. A new Broker connection always receives a new epoch; old registrations cannot be replayed.
8. On control disconnect or protocol failure, stop accepting registrations from that connection and revoke every launch entry for its epoch. Close all HAIP slots associated with those entries, then clear their slot-to-launch mappings.
9. Do not silently reconnect and preserve the previous epoch. Reconnection is a new epoch and requires fresh launches.

The epoch is a freshness/correlation boundary, not authentication by itself.

## 6. Launch transaction

The only permitted launch sequence is:

1. Receive an authenticated Broker launch request over the already authenticated control connection.
2. Resolve the requested app ID against the protected installer registry; require enabled state and launch policy.
3. Resolve the executable only from the verified package/install record. Never accept an arbitrary executable path from the app.
4. Generate a fresh 128-bit launch nonce using the OS CSPRNG.
5. Start the process through `ha_process_start()` with a validated absolute executable path and argv. No shell is involved.
6. Record the returned child PID, app ID, nonce, and current Broker epoch in the launch registry.
7. If recording fails, terminate the child and do not allow channel registration.
8. Deliver only the app-side socket endpoint to the child through the launcher's controlled descriptor inheritance or another explicitly protected handoff.
9. Accept the matching channel registration only over the authenticated Broker control FD.
10. Match app ID + child PID + nonce + current epoch against the daemon-owned launch registry.
11. Adopt the server-side endpoint into a free HAIP slot.
12. Record the exact HAIP slot index against the matched launch entry. If slot adoption or mapping fails, close the received FD and revoke/terminate the launch; do not leave a half-registered launch.

The registry match must not be consumed irreversibly before the daemon knows it can complete slot adoption. The core now provides two-phase `ha_launch_registry_begin_match()` / `commit_match()` / `abort_match()` operations. The daemon integration must call `begin_match()` before adoption, then `commit_match()` only after the slot and mapping are established; every failure path must call `abort_match()` (and close any adopted descriptor/slot). The legacy `ha_launch_registry_match()` remains a convenience begin+commit operation and must not be used by the future descriptor-adoption transaction.

## 7. Slot-to-launch mapping and revocation

The Launch Registry now supports explicit adopted-slot binding:

- `ha_launch_registry_bind_slot()` binds a committed launch tuple to one exact
  HAIP slot index.
- `ha_launch_registry_unbind_slot()` clears only that slot mapping on HAIP
  EOF/error/explicit close.
- Child-exit and Broker-epoch cleanup continue to revoke launch records
  independently of channel binding.

The daemon must maintain a bounded mapping for each adopted slot:

- slot index;
- app ID (copied from the registry-owned trusted record);
- child PID;
- launch nonce;
- Broker epoch;
- active flag.

This mapping is daemon-owned and is never populated from an HAIP hello frame.

Required connection-manager support before integration:

- Close one slot by index, idempotently.
- Notify the owner thread when a slot closes because of EOF, protocol error, send failure, or explicit revocation; alternatively expose enough state to reliably detect slot transitions after each poll cycle.
- Ensure a close operation clears session state, pending transport state, trusted app ID, and FD ownership exactly once.

Revocation rules:

- **Child exit:** process-supervisor callback revokes the PID's launch records, closes every slot mapped to those exact launch records, then clears mappings. PID is used only as the supervisor's reaped-child cleanup index; the mapping still identifies the full app/nonce/epoch launch instance.
- **Broker disconnect:** close all slots whose mapping has the disconnected epoch, revoke that epoch, then clear mappings.
- **HAIP peer disconnect:** close/clear the slot mapping. The launch entry may remain active until child exit or Broker epoch revocation, but it must not be eligible for a second channel registration.
- **Failed launch:** terminate/reap the child and revoke its launch record; no slot may remain.
- **App disable/uninstall:** prevent new launches immediately, then revoke all active launches for that app and close their slots. Package deletion must wait until no process still uses the package files.

The order is deliberate: stop new registrations, close channels and invalidate sessions, revoke launch records, then release process/slot bookkeeping.

## 8. Registry and process API changes likely required

Do not add all of these speculatively in one patch. Implement and test them as small changes:

1. Protected app-registry loader with a documented on-disk format and strict owner/mode checks.
2. Broker control state machine for accept, registration, disconnect, and protocol errors.
3. Two-phase launch-registry match/commit or explicit rollback semantics.
4. HAIP manager single-slot close and slot-close notification/state observation.
5. Daemon slot-to-launch mapping with exact tuple comparisons.
6. Daemon-owned process supervisor setup and PID-reap callback.
7. Broker disconnect epoch revocation.
8. Combined owner-thread poll loop.
9. Installer/uninstaller hooks for disable and active-launch revocation.

The existing process-exit callback can remain PID-based because it runs only after the supervisor reaps a child. It must not be exposed as an app-facing identity or authorization API.

## 9. Failure handling and cleanup

Every failure path must be atomic from the perspective of externally visible state:

- Close any unadopted SCM_RIGHTS descriptor.
- If adoption succeeded but mapping insertion fails, close that exact slot immediately.
- If launch-registry recording succeeded but process handoff fails, terminate/reap the child and revoke the exact launch record.
- If Broker disconnect occurs during registration, reject the incomplete transaction and close all descriptors received from that epoch.
- If a child exits while a registration is pending, reject it because the launch tuple is no longer active.
- If the daemon is stopping, stop accepting new Broker work before closing client slots and control FDs.
- Never continue in a partially trusted mode after registry, CSPRNG, peer-credential, or lifecycle bookkeeping failure.

## 10. Required tests before enabling Broker mode

### Trust and configuration
- Missing Broker UID/GID, Broker UID equal to ordinary-app UID, and invalid protected registry all prevent Broker mode from starting.
- Registry path symlink, wrong owner/mode, duplicate app ID, malformed digest, oversized file, truncated record, and unknown schema version are rejected.
- A same-UID ordinary app cannot connect as Broker.

### Registration
- Wrong epoch, PID, app ID, nonce, disabled app, duplicate registration, and stale registration are rejected.
- Missing/extra/truncated SCM_RIGHTS descriptors are rejected without FD leaks.
- Full HAIP slot table does not consume a launch registration.
- Slot adoption failure rolls back the launch's registration state.

### Lifecycle
- Child exit closes its exact channel and revokes its launch.
- Broker disconnect closes all and only channels from that epoch.
- HAIP peer EOF clears the slot mapping without making the launch eligible for duplicate registration.
- PID reuse cannot close a later launch's channel.
- Broker restart rejects all registrations from the previous epoch.
- Daemon shutdown closes all descriptors and leaves no child or slot untracked.

### Regression and target compatibility
- Existing direct-UID mode, if retained, is a separately selected profile and cannot bypass Broker policy in shared-UID mode.
- Run GCC and Clang host tests.
- Cross-compile for ARMv7 EABI5 hard-float and AArch64 as applicable.
- Validate runtime behavior on the actual target libc/kernel combinations. Cross-compilation alone is not runtime validation.

## 11. Enablement gate

Broker mode MUST remain disabled until all of these are complete:

- protected Broker execution identity;
- protected installer-backed app registry loader;
- authenticated Broker state machine;
- launch transaction and two-phase registration semantics;
- slot-to-launch mapping and exact revocation;
- child-exit and Broker-disconnect cleanup;
- combined owner-thread event loop;
- required adversarial and lifecycle tests.

Until then, the existing daemon's empty-registry rejection behavior is correct and must remain fail-closed.
