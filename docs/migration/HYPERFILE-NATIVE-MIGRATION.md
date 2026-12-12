# HyperFile Native Migration Plan

Source: https://github.com/yizigezi/hyperfile  
Target: https://github.com/CoraTech-Wear/HyperAppsRuntime

Status: source inventory and migration boundaries. No HyperFile source has been moved yet.

## Objective

Move reusable native capabilities into HyperAppsRuntime while keeping HyperFile-specific behavior in HyperFile. The existing MiniApp remains the UI and JavaScript host. Migration is incremental: HyperFile must continue to build and run between steps.

## Source inventory and destination

| Existing source | Responsibility | Destination | Migration rule |
|---|---|---|---|
| native/file_manager.c and .h | Root-relative listing, mkdir, delete, copy, path resolution | Runtime filesystem service | Reimplement behind portable APIs; keep JSON formatting and app policy out of Core. Review symlink and TOCTOU safety. |
| native/local_ops_plugin.c | QuickJS JSAPI, async fork/wait tasks, AMR install/update, app start/uninstall, script execution | Runtime task/process services plus HyperFile adapter | Move bounded task scheduling and generic process primitives. Keep AMR and HyperFile app actions in HyperFile. Never expose arbitrary shell execution as a generic Runtime API. |
| native/http_server.c and .h | HTTP upload/download, auth, app registry endpoints, file transfer | HyperFile service using Runtime services | Keep routes, auth policy, web UI, and HyperFile semantics in HyperFile. Extract only reusable socket/stream/task primitives. |
| native/http_plugin.c | QuickJS wrapper for HTTP server | Transitional MiniApp bridge | Replace direct thread/server ownership with Runtime-backed calls while preserving current JS-facing behavior during migration. |
| native/http_controller_plugin.c | Locate/copy daemon binaries, launch/stop daemon, control socket | Transitional HyperFile host adapter | Daemon supervision belongs to Runtime Host long term. Keep app-specific package paths and package discovery outside Core. |
| native/epub_parser.c and third_party/miniz | EPUB ZIP/container parsing and text extraction | Optional EPUB/document module | Keep out of Core. Make it standalone with explicit allocator and bounded input/output before registering it as an optional module. |
| native/epub_plugin.c | QuickJS async task registry and EPUB API | HyperFile adapter plus Runtime task service | Remove detached pthread-per-parse; submit bounded Runtime tasks and marshal completion to the MiniApp JS owner thread. |
| native/amr_info.c and .h | AMR manifest parsing and App ID checks | HyperFile package module | App/package-specific; do not move into generic Runtime Core. |
| native/amr_update.c and updater_main.c | HyperFile self-update | HyperFile updater | Keep app-specific update policy in HyperFile. Runtime may later provide safe process/file primitives. |
| native/app_manager.c and .h | HyperFile app registry, install state, start/uninstall policy | HyperFile application-management module | Keep policy and registry in HyperFile; move only generic process lifecycle primitives to Runtime Host. |
| native/web_shell.c and .h | Embedded HyperFile upload/login pages | HyperFile service | Remains app-specific UI/content. |
| native/httpd_main.c | Standalone HyperFile HTTP daemon entry point | HyperFile daemon initially | Do not fold HTTP routes into Runtime Core. |
| native/third_party/miniz | ZIP/DEFLATE dependency | Optional EPUB module dependency | Preserve its license and isolate it from Core. |
| libs/*.so | Architecture-specific compiled binaries | Build artifacts only | Rebuild against the Runtime ABI; do not copy old binaries into Runtime. |

## Migration order for fastest useful result

### Stage 0 — Runtime Core foundation

- C11 project and CMake baseline.
- Public status/version headers.
- Runtime lifecycle and allocator interface.
- Minimal tests and CI.

### Stage 1 — Runtime task service

This unlocks the largest cross-cutting improvement:
- Bounded task queue.
- Configurable worker count; default zero/disabled.
- Explicit submit/cancel/query/release lifecycle.
- Completion callback dispatch into a host-provided event loop.
- No per-operation detached thread creation.
- No implicit daemon startup in Embedded mode.

### Stage 2 — Filesystem service

Port useful operations from native/file_manager.c behind generic APIs:
- stat/type/size;
- directory iteration;
- mkdir;
- open/read/write/close;
- copy/remove;
- canonical/root-relative path validation.

Use a Platform Adapter. Linux path traversal protection should be descriptor-relative (for example openat with no-follow constraints) where available; string-prefix checks alone are insufficient. Keep JSON serialization in the HyperFile bridge, not Runtime Core.

### Stage 3 — MiniApp Native Bridge

- Keep MiniApp as UI and JS host.
- Add a thin bridge translating MiniApp calls to Runtime C APIs.
- Copy data across the JS/native boundary; never share JS engine pointers with Runtime workers.
- Deliver async completions on the host's valid JS callback thread.
- Retain current JS-facing method names until each caller is migrated and tested.

### Stage 4 — HTTP and file transfer

- Keep HyperFile routes, authentication, upload page, and app registry behavior in HyperFile.
- Replace blocking/independent worker behavior with Runtime task and filesystem services.
- Move daemon supervision only after Runtime Host/process APIs exist.
- Preserve current network behavior and access-control checks.

### Stage 5 — EPUB

- Keep EPUB parsing optional and outside Core.
- Reuse the existing parser/miniz initially, but remove detached-thread-per-request behavior.
- Bound archive size, entry size, total extracted text, task count, and result retention.
- Return results through host-thread completion dispatch.

### Stage 6 — Retire legacy native helpers

Only after target-side parity tests:
- Remove duplicated file/process/thread implementations.
- Rebuild ARMv7 hard-float / glibc 2.23 artifacts against the new ABI.
- Keep HyperFile app-specific package/update logic in its own repository.

## Compatibility and safety constraints

- No data-directory migration is part of this work.
- Existing HyperFile JS-facing APIs remain compatible during each migration stage.
- No arbitrary shell execution API is added to Runtime.
- No unbounded queues or detached thread-per-request behavior.
- No JS engine is required by Runtime Core.
- Core must not depend on HyperFile headers, IDs, paths, manifest formats, or business logic.
- Existing shared libraries are not proof of source compatibility; target binaries must be rebuilt and checked.
- Every stage must pass host tests before ARMv7 device validation.

## First migration acceptance criteria

1. HyperAppsRuntime builds as a minimal C11 library with JS disabled.
2. Runtime lifecycle and allocator tests pass.
3. A Runtime task can be submitted and completed without creating a thread per request.
4. Filesystem APIs operate under a configured root and reject traversal/symlink escapes.
5. MiniApp can call Embedded Runtime through a native bridge without changing its UI/page architecture.
6. HyperFile continues using its app-specific HTTP, AMR, app-manager, and EPUB behavior until replacements pass device tests.
