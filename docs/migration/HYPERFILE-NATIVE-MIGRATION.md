# HyperFile Native Migration Plan

Source: https://github.com/yizigezi/hyperfile  
Target: https://github.com/CoraTech-Wear/HyperAppsRuntime

Status: source inventory and migration boundaries. No HyperFile source has been moved yet.

## Objective

Move reusable native capabilities into HyperAppsRuntime while keeping HyperFile-specific behavior in HyperFile. HyperFile currently uses MiniApp as its frontend, but HyperAppsRuntime is frontend-independent: MiniApp is the first X5 client adapter, while a future LVGL frontend must be able to reuse the same Daemon, HAIP protocol, service APIs, business packages, and data without Runtime changes. Runtime owns reusable native services and independently managed business services. On X5, the current MiniApp adapter communicates with the Runtime Daemon through HAIP and does not load each business service's native libraries.

No user data migration is part of this work.

## Target deployment model

- One HyperAppsRuntime Daemon manages installed apps, service discovery, permissions, IPC, process supervision, and idle reclamation.
- Frontends are replaceable clients. The current MiniApp adapter is thin and owns only MiniApp/Vue/JS integration; a future LVGL adapter owns LVGL rendering/input integration. Neither frontend framework is a Runtime dependency.
- Shared capabilities are exposed as Runtime services. Multiple apps/frontends call one service instance rather than each loading its own implementation.
- Application-specific native business binaries are installed under Runtime-managed package locations and launched on demand, independent of the frontend package.
- Hybrid isolation applies: trusted small system modules may be Daemon-resident; business services default to separate processes.
- Service lifecycle is on-demand with idle reclamation. Active requests, background work, dependent services, and pinned handles prevent premature stop.
- JSON IPC carries control and metadata only. File handles and bounded chunked data channels carry bulk content; shared memory is a later optimization.

## Source inventory and destination

| Existing source | Responsibility | Destination | Migration rule |
|---|---|---|---|
| native/file_manager.c and .h | Root-relative listing, mkdir, delete, copy, path resolution | Runtime filesystem service | Reimplement behind portable APIs; file handles and chunked transfer; keep HyperFile path policy and JSON formatting in its adapter. |
| native/local_ops_plugin.c | QuickJS JSAPI, async fork/wait tasks, AMR install/update, app start/uninstall, script execution | Runtime task/process services plus HyperFile package adapter | Move bounded task scheduling and generic managed-service lifecycle. Keep AMR and HyperFile app/package policy in HyperFile. Never expose arbitrary shell execution. |
| native/http_server.c and .h | HTTP upload/download, auth, app registry endpoints, file transfer | HyperFile service using Runtime services | Keep routes, auth policy, web UI, and HyperFile semantics in HyperFile. Use Runtime filesystem, task, and network services. |
| native/http_plugin.c | QuickJS JSAPI wrapper for HTTP server | MiniApp IPC bridge / compatibility adapter | Replace direct thread/server ownership with Runtime-backed service calls while preserving JS-facing behavior during migration. |
| native/http_controller_plugin.c | Locate/copy daemon binaries, launch/stop daemon, control socket | Transitional HyperFile adapter | Runtime Daemon becomes the manager. Remove HyperFile-owned Runtime supervision after parity; keep package-specific paths outside Core. |
| native/epub_parser.c and third_party/miniz | EPUB ZIP/container parsing and text extraction | Optional HyperFile EPUB business service | Keep parser outside Core. Bound archive, entry, output, memory, and task sizes. |
| native/epub_plugin.c | QuickJS async task registry and EPUB API | HyperFile UI adapter plus EPUB service | Replace detached pthread-per-parse with bounded service requests; return only UI-required metadata/text chunks. |
| native/amr_info.c and .h | AMR manifest parsing and App ID checks | HyperFile package module | App/package-specific; do not move into generic Runtime Core. |
| native/amr_update.c and updater_main.c | HyperFile self-update | HyperFile updater | Keep app-specific update policy in HyperFile. Runtime may provide safe package/file/process primitives. |
| native/app_manager.c and .h | HyperFile app registry, install state, start/uninstall policy | HyperFile application adapter | Runtime owns Runtime service package registration and lifecycle; HyperFile retains its own MiniApp/UI and product-level install policy. |
| native/web_shell.c and .h | Embedded HyperFile upload/login pages | HyperFile service | Remains app-specific UI/content. |
| native/httpd_main.c | Standalone HyperFile HTTP daemon entry point | HyperFile service initially | Keep HTTP routes and product policy out of Runtime Core. Reassess whether it should remain a separate process after Runtime network service is available. |
| native/third_party/miniz | ZIP/DEFLATE dependency | Optional EPUB service dependency | Preserve its license and isolate it from Core. |
| libs/*.so | Architecture-specific compiled binaries | Build artifacts only | Do not copy old binaries into Runtime. Rebuild service binaries against the target ABI and package contract. |

## Migration order

### Stage 0 — Core and target foundation

- Keep the existing C11 Core, public ABI, allocator, and lifecycle.
- Finalize ABI compatibility and ARMv7 hard-float build.
- Keep the minimal Core free of POSIX, JS engine, and HyperFile dependencies.

### Stage 1 — Daemon and HAIP control plane

- Implement a single-instance Linux/Buildroot Daemon.
- Add Unix Domain Socket transport with length-prefixed frames.
- Add bounded JSON codec, request IDs, sessions, timeouts, and cancellation.
- Authenticate local peers and bind sessions to Runtime-registered app identities.
- Implement bounded backpressure and disconnect cleanup.

### Stage 2 — App and Service Manager

- Define manifest fields for Runtime business packages, service IDs, API versions, dependencies, permissions, budgets, and idle policy.
- Register installed MiniApps and stage business binaries in Runtime-managed locations.
- Resolve service dependencies and start services on first request.
- Default business services to separate managed processes.
- Track clients, active calls, dependent services, background work, and open handles.
- Stop a service only after its idle timeout and only when no active references remain.

### Stage 3 — Shared task and filesystem services

- Add bounded task submit/query/cancel/release.
- Add root-scoped filesystem APIs, explicit handles, pagination, and partial read/write semantics.
- Transfer file data through bounded chunks or a dedicated data channel; never Base64 large files into JSON.
- Keep file copy/move inside Runtime services when possible.
- Enforce traversal and symlink protections using descriptor-relative Linux operations where available.

### Stage 4 — Frontend Client Adapter

- Define a host-neutral Runtime Client Adapter contract independent of UI frameworks and scripting engines.
- Implement the first X5 adapter for MiniApp, including its native bridge and JS owner-thread completion dispatch.
- Keep MiniApp/Vue/Falcon/QuickJS types out of Core, HAIP, and service APIs.
- A future LVGL adapter must implement the same client contract and dispatch completions/events on the LVGL owner event loop.
- Register the installed app identity through a trusted host/installer mechanism; do not accept arbitrary client-supplied app IDs as authentication.
- Keep existing HyperFile JS-facing method names only in the MiniApp compatibility adapter until each caller is migrated and tested.

### Stage 5 — HyperFile service migration

- Move reusable filesystem and task behavior first.
- Keep HTTP routes, authentication, web UI, AMR, app-specific package policy, and product behavior in HyperFile.
- Move EPUB parsing into an optional managed business service.
- Return only UI-required data and stream large content in bounded chunks.
- Remove duplicated native libraries from the MiniApp package only after Runtime service parity and target tests.

### Stage 6 — Inter-app services and module reuse

- Expose stable service IDs and versioned RPC contracts independent of frontend technology.
- Add permission-checked events and service discovery.
- Allow multiple MiniApps to reuse shared HTTP/TLS, filesystem, and other services.
- Keep app-to-app calls brokered by Runtime initially; direct channels are a later optimization.
- Add shared-memory transport only if ARMv7 benchmarks justify its complexity.

### Stage 7 — Retire legacy helpers

Only after target-side parity tests:
- Remove duplicated file/process/thread implementations.
- Rebuild ARMv7 hard-float / glibc 2.23 service binaries against the new ABI.
- Preserve HyperFile app-specific package/update logic in its own repository.
- Keep user data paths and contents unchanged.

## Compatibility and safety constraints

- Runtime Core, Daemon, HAIP, service APIs, and business packages must not depend on MiniApp, Falcon, QuickJS, Vue, or LVGL.
- Frontend-specific code is isolated in replaceable client adapters. MiniApp is the first X5 adapter; LVGL is a future adapter, not a Runtime dependency.
- No data-directory migration is part of this work.
- Existing HyperFile JS-facing APIs remain compatible during each migration stage.
- No arbitrary shell execution API is added to Runtime.
- No unbounded queues or detached thread-per-request behavior.
- No untrusted application binary is loaded into the Daemon process.
- Runtime Core does not depend on HyperFile headers, IDs, paths, manifest formats, or business logic.
- Service identity and permissions are verified by Runtime; client-supplied app IDs are not authentication.
- A service is not reclaimed while it has active requests, background work, dependencies, or pinned handles.
- Shared dependencies are not uninstalled while referenced by any registered app/service.
- Existing shared libraries are not proof of source compatibility; target binaries must be rebuilt and checked.
- Every stage must pass host tests before ARMv7 device validation.

## First end-to-end acceptance criteria

1. Runtime builds as a minimal C11 Core with JS disabled.
2. Daemon starts once and exposes a Unix Domain Socket with bounded HAIP framing.
3. A registered MiniApp connects through a thin native bridge and is authenticated as its installed app identity.
4. A service is started on demand, receives an RPC request, and returns a bounded response.
5. A second authorized MiniApp can call the same service instance.
6. The service is reclaimed after its idle timeout only when no active work or references remain.
7. The current MiniApp UI and JS/page lifecycle remain unchanged; no MiniApp-specific assumptions leak into Runtime. A future LVGL frontend can use the same HAIP services.
8. No large file content is transported as JSON/Base64.
9. Host tests pass; ARMv7 device behavior is reported separately and is not claimed until tested.
