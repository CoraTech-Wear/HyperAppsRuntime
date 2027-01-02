# HyperApps MiniApp Runtime Adapter v0.1

**Status:** Integration contract draft  
**Target Runtime branch:** `feature/native-runtime-v0.1`  
**Scope:** First integration of the existing MiniApp-based HyperApps frontend with Cora Platform Native Runtime.

This document defines the frontend boundary only. It does not claim that the MiniApp adapter or the Runtime filesystem service is already implemented.

## 1. Goal

Keep the existing MiniApp UI and JS-facing APIs working while moving privileged native work behind HyperAppsRuntime. The MiniApp must not implement HAIP framing, authenticate itself by supplying an `app_id`, or access Runtime-owned files directly.

Initial flow:

```text
Existing MiniApp pages / JS APIs
          |
HyperApps compatibility facade (JS)
          |
Native Bridge (small platform-specific module)
          |
Authenticated app channel + HAIP client
          |
HyperAppsRuntime Daemon
          |
permission-checked Runtime services
```

The bridge is a transport adapter, not a policy boundary. Runtime derives app identity from the trusted launch/registration path and checks permissions for every service request.

## 2. Responsibilities

### MiniApp compatibility facade

- Preserve existing JS API names and callback/event conventions where practical.
- Translate calls to a small, versioned bridge API.
- Keep UI state, navigation, dialogs, and rendering in the existing frontend.
- Never accept a caller-provided app ID as proof of identity.
- Never expose arbitrary shell execution or raw host filesystem paths.
- Dispatch asynchronous completions on the MiniApp/JS owner thread.

### Native Bridge

- Own the app-side authenticated channel and HAIP framing/codec.
- Correlate request IDs and responses; support cancellation and disconnect completion.
- Enforce frame and payload bounds before allocation.
- Expose only the bridge operations required by the compatibility facade.
- Close the channel on app teardown and report a deterministic disconnected state.
- Use the Runtime's trusted launch/broker registration flow. A plain Unix socket connection plus a JS-supplied app ID is not an acceptable substitute.

### Runtime

- Authenticate the peer and bind the connection to an installed app identity.
- Enforce app enablement and per-method permissions server-side.
- Return stable Runtime status codes and bounded responses.
- Keep filesystem roots and secret material inside Runtime-managed services.

## 3. Initial bridge surface

The first adapter milestone should expose only these operations:

| Bridge operation | Runtime capability | Notes |
|---|---|---|
| `runtime.getStatus()` | Daemon health/version query | Read-only; includes protocol/API versions and available services. |
| `apps.list()` | Installed app registry query | Return only metadata visible to the caller. |
| `apps.start(appId)` | Native HAR launch broker | Caller must hold the relevant management permission; never launch arbitrary paths. |
| `apps.stop(appId)` | Process supervisor | Same authorization requirement as start. |
| `files.stat(path)` / `files.list(path, page)` | FileKit | Enable only after `runtime.files` server dispatch and root policy exist. |
| `files.read(handle, offset, length)` / `files.write(handle, offset, data)` | FileKit data channel | Bounded chunks; do not put file payloads in JSON/Base64. |

The bridge must report an unsupported capability rather than silently falling back to direct privileged access.

## 3.1 Host-neutral C bridge SDK

The first reusable C bridge surface is now present:

- Public header: `include/hyperapps/miniapp_bridge.h`
- Implementation: `src/bridge/miniapp_bridge.c`
- Unit test: `tests/unit/test_miniapp_bridge.c`
- Public API prefix: `ha_miniapp_bridge_*`

The SDK wraps the existing asynchronous client and adds a host-facing JSON size limit. It is intentionally independent of QuickJS, WebView, MiniApp UI code, and platform socket APIs. A host supplies non-blocking send/cancel callbacks and forwards decoded responses through the owner-thread delivery function.

This is the reusable bridge core, not yet a complete deployable MiniApp integration: a concrete authenticated platform transport, JS-engine binding, service implementations, and target-device packaging remain separate work.

## 4. Request and completion contract

- Every request has a monotonically allocated, non-zero request ID within the client session.
- Requests include a service ID, method, and bounded JSON parameters.
- Responses match the request ID and contain a Runtime status plus bounded JSON result.
- Cancellation is best-effort and must still complete the client-side request exactly once.
- On disconnect, all pending requests complete with a disconnected status.
- Borrowed response buffers are valid only for the duration documented by the native client callback; the JS facade must copy data it retains.
- All JS callbacks/events are delivered on the JS owner thread, never directly from a socket/poll thread.

The existing `ha_client_t` API is the host-neutral request/callback layer. The platform bridge supplies its non-blocking send/cancel transport and feeds decoded responses through the owner-thread delivery API.

## 5. Identity and permissions

- The bridge obtains its identity from the trusted installer/launch integration.
- The Daemon's authenticated launch record and broker channel bind the process to the registered app.
- A request's app identity is derived from the authenticated HAIP session, never from request JSON.
- App management operations require explicit management permissions.
- File handles are opaque, scoped to the authenticated app and session, and invalid after disconnect.
- Shared storage requires an explicit grant. App-private storage is the default.
- Ambiguous UID/GID mappings and untrusted launch metadata fail closed.

## 6. Compatibility rollout

1. Add the Native Bridge without changing existing page layouts or JS API names.
2. Route one read-only health/status call through Runtime and verify owner-thread callback delivery.
3. Add app listing and lifecycle operations after their Runtime service dispatch is available.
4. Migrate filesystem calls only after FileKit has end-to-end server implementation, permission checks, root/symlink protections, and bounded read/write.
5. Keep the legacy implementation behind a temporary compatibility switch until parity is verified on the target device.
6. Remove duplicated native helpers only after the corresponding Runtime path passes the existing device regression suite.

No user data is moved or deleted during adapter rollout. Existing bookshelf and application data paths remain unchanged until a separately tested migration is approved.

## 7. Acceptance criteria

- Existing MiniApp pages start and navigate unchanged with the bridge present.
- The bridge connects only through the trusted app-launch identity flow.
- Runtime rejects spoofed app IDs and unauthorized service calls.
- A status request completes asynchronously on the JS owner thread.
- Request timeout, cancellation, peer disconnect, and Daemon restart do not leak pending requests.
- Frame, JSON, and file-chunk limits are tested.
- File operations are not enabled until the Runtime service implementation exists.
- CI builds the bridge against the target ABI where its SDK is available; generic ARM success is not reported as E7Pro validation.
- Final acceptance includes the user's E7Pro ADB deployment and device regression run.

## 8. Current integration blockers

- The MiniApp frontend source is in the user's HyperFile repository; the frontend adapter still needs to be wired there. The repository `CoraTech-Wear/hyperapps-repo` is only the app index.
- Runtime FileKit currently has an SDK facade and unit tests, but the complete `runtime.files` Daemon service (including read/write data transport) must be implemented before filesystem migration.
- The exact platform-specific trusted launch/broker handoff must be wired into the MiniApp host bridge; a normal JS socket client is insufficient.

These blockers do not prevent implementing and testing the host-neutral contract or Runtime-side service work.
