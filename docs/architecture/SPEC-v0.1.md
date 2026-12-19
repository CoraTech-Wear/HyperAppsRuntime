# HyperAppsRuntime Architecture Specification

**Version:** 0.1  
**Status:** Initial architecture baseline  
**Core language:** C11  
**Primary targets:** Linux / Buildroot (ARMv7), Vela-class RTOS  
**Repository:** CoraTech-Wear/HyperAppsRuntime

---

## 1. Purpose and scope

HyperAppsRuntime is a lightweight, cross-platform application runtime and native service layer. It is an independent project and must not depend on HyperFile or any single application.

The runtime provides a stable C ABI for lifecycle management, task scheduling, resource management, native services, optional scripting backends, and communication between hosts and services.

### 1.1 Primary integration model

On the Youdao Dictionary Pen, HyperAppsRuntime uses a **Daemon-first, frontend-independent, service-oriented deployment**. A frontend is a replaceable presentation client, not a Runtime dependency:

- The current Youdao MiniApp frontend owns its UI rendering, Vue/page lifecycle, navigation, and JavaScript context.
- A future LVGL frontend may own native UI rendering and input/event lifecycle without changing Runtime Core, Daemon, service APIs, packages, or HAIP.
- Any installed frontend application may register with HyperAppsRuntime and obtain a Runtime-managed application identity and IPC session through a host-specific adapter.
- Frontend packages contain only a thin Runtime Client Adapter; they do not bundle each business service's native libraries.
- Application-specific native business binaries are installed into Runtime-managed package locations and launched on demand as managed services.
- Frontends request only the data needed to render UI. Business processing, file operations, network work, and long-running tasks execute in Runtime services.
- Multiple applications may consume one shared service instance. Runtime performs service discovery, authorization, lifecycle management, and request routing.
- Application-to-application communication is exposed through Runtime-mediated RPC/events and authorized data channels, independent of the frontend technology.

Daemon mode is the default deployment on X5. Embedded mode remains a supported compatibility, test, and constrained-platform option, not the primary X5 integration path. No frontend UI code, rendering framework, navigation, or presentation lifecycle is moved into Runtime.

The Runtime does not require, embed, or render MiniApp, Vue, LVGL, or any other frontend framework.

### 1.2 Application classes

1. **Native Application** — a native C/C++ program using the Runtime C ABI.
2. **Script Application** — an application using an optional scripting backend supplied by the runtime.
3. **Frontend Host Application** — an external presentation host (for example, Youdao MiniApp today or LVGL in a future native UI build) that owns its own rendering/input lifecycle and calls Runtime services through a host-specific adapter.

A Host Application does not need to load a second JavaScript engine.

### 1.3 Goals

- Small resident footprint and predictable resource use on ARMv7/Buildroot.
- Portable C11 Core with OS-specific behavior isolated behind Platform Adapters.
- Daemon-first deployment on X5, with Embedded compatibility mode.
- Hybrid isolation: trusted lightweight system services may run in the Daemon; application business services default to separate managed processes.
- Service-based sharing: multiple apps reuse one authorized service instance rather than loading duplicate business modules.
- On-demand service startup and idle-time reclamation.
- Hybrid event-loop and optional bounded worker scheduling.
- Optional JavaScript engine integration; any frontend's scripting engine remains host-owned and is not required by Runtime.
- Static and dynamic native modules, with explicit process-vs-in-process placement.
- Versioned, documented C ABI and versioned HAIP protocol.
- JSON for bounded control messages; separate data channels for bulk payloads.
- App installation/registration, service discovery, inter-app RPC/events, and capability permissions.
- Build-time feature selection.

### 1.4 Non-goals for v0.1

- Mandating or embedding any particular frontend framework (MiniApp, Vue, LVGL, or otherwise).
- Requiring a JavaScript engine to build or run the Core or Daemon.
- Providing a browser or DOM implementation.
- Loading every application business module into the Daemon process.
- Supporting large binary payloads inside JSON IPC messages.
- Allowing applications to bypass Runtime identity, service discovery, or permission checks.
- Exposing unrestricted shell execution as a generic Runtime API.
- Maintaining a permanent Falcon API compatibility layer.
- Defining a public application marketplace or GUI manager.
- Requiring Bremm or HyperFile as a dependency.

## 2. Architecture overview

The architecture is divided into six logical layers:

1. **Frontend Host Layer** — owns presentation, rendering, input, navigation, and frontend-specific lifecycle (for example MiniApp/Vue or LVGL).
2. **Runtime Client Adapter** — thin frontend-specific transport adapter; authenticates the local session and dispatches completions onto the frontend's permitted owner thread/event loop.
3. **Runtime Daemon / Manager** — owns app registration, package metadata, service discovery, permissions, IPC routing, service lifecycle, and managed-process supervision.
4. **Runtime Core** — C11 lifecycle, allocator, bounded scheduler interfaces, service registry contracts, and resource accounting.
5. **Service and Business Process Layer** — shared system services and per-app business services, normally isolated in separate processes.
6. **Platform Adapter** — Linux/Buildroot, Vela, or another OS/RTOS implementation.

The Core must not include POSIX headers or call OS-specific APIs directly. OS operations must pass through Platform Adapter interfaces. Daemon/Host code may use platform facilities through those adapters.

### 2.1 Runtime modes

**Daemon mode (primary on X5)**
- A single manager Daemon starts at system boot and owns the Runtime control plane.
- Frontend clients and managed services connect through HAIP over Unix Domain Sockets.
- The Daemon registers installed applications, resolves service dependencies, authorizes calls, starts/stops services, and supervises managed processes.
- Shared system services may execute in the Daemon only when their trust, fault, and resource profile permits it.
- Application business services default to separate managed processes.
- Large data uses a dedicated data channel or file-handle operation, not JSON payloads.

**Embedded mode (compatibility / test mode)**
- Runtime Core executes in the host process without a Daemon or IPC.
- It is useful for unit tests, development, and targets without process support.
- Embedded contexts are logical isolation only and are not security boundaries.
- Embedded mode must not silently start a Daemon.

**Hybrid platform deployment**
- A platform may combine a Daemon with selected in-process system modules and separate business-service processes.
- On Vela or other systems without MMU/process support, capability reporting must accurately state that separate-process isolation is unavailable; static modules or cooperative service contexts may be used without claiming security isolation.

### 2.2 Process management model

The business isolation model is **hybrid**:

- **Daemon-resident system module:** trusted, lightweight, broadly shared primitives whose failure and memory profile are acceptable inside the manager.
- **Managed business service:** application-specific or complex native business logic, launched as a separate process by the Daemon by default.
- **External client:** any frontend host or already-running process that connects to the Daemon.
- **Embedded context:** compatibility/test execution inside an existing process; never treated as a security boundary.

The Daemon Host owns process creation, termination, restart policy, health checks, and child reaping. The portable Core defines lifecycle and service contracts but does not call fork/exec or own OS process supervision.

A service may be placed in-process only through an explicit trusted placement policy. Application packages cannot self-declare that they are trusted to run inside the Daemon. On platforms without process isolation or an MMU, the Runtime must report the actual capability profile and must not describe logical contexts as secure process isolation.

## 3. Runtime Core

The Core is a small C11 library and must be usable without JavaScript, filesystem, network, dynamic loading, or daemon support.

### 3.1 Core responsibilities

- Runtime initialization and shutdown.
- ABI/version negotiation.
- Capability discovery.
- Application/context state tracking.
- Task submission and completion dispatch.
- Resource accounting and allocation interfaces.
- Service registration and lookup.
- Platform-independent error reporting.
- Optional module lifecycle coordination.

### 3.2 Core exclusions

The Core must not:
- Depend on a particular JS engine.
- Own UI rendering or page navigation.
- Call shell commands as a substitute for native services.
- Assume Linux, pthreads, fork, dlopen, or Unix sockets exist.
- Start worker threads or background services implicitly from a simple API call.
- Perform unbounded allocations or accept unbounded queues by default.

### 3.3 Public API design principles

- C ABI with extern "C" guards for C++ consumers.
- Opaque handles for runtime, application, task, and module objects.
- Explicit ownership and lifetime rules.
- Versioned structures with struct_size and ABI version fields.
- Fixed-width integer types for protocol and persistent formats.
- size_t and pointers are allowed in local in-process ABI structures only; they are not wire-format fields.
- All public functions return a common status code unless a function explicitly documents another return convention.
- No exceptions, RTTI, or C++ standard library dependency in the Core.

Illustrative API shape (names are provisional and do not imply implementation exists):

    typedef struct ha_runtime ha_runtime_t;
    typedef struct ha_app ha_app_t;
    typedef struct ha_task ha_task_t;

    typedef enum {
        HA_OK = 0,
        HA_ERR_INVALID_ARGUMENT = -1,
        HA_ERR_NOT_SUPPORTED = -2,
        HA_ERR_NO_MEMORY = -3,
        HA_ERR_BUSY = -4,
        HA_ERR_TIMEOUT = -5,
        HA_ERR_PERMISSION = -6,
        HA_ERR_IO = -7,
        HA_ERR_INTERNAL = -8
    } ha_status_t;

    typedef struct {
        uint32_t struct_size;
        uint32_t abi_version;
        uint32_t flags;
        void *user_data;
    } ha_runtime_config_t;

    ha_status_t ha_runtime_create(
        const ha_runtime_config_t *config,
        ha_runtime_t **out_runtime);

    ha_status_t ha_runtime_start(ha_runtime_t *runtime);
    ha_status_t ha_runtime_stop(ha_runtime_t *runtime);
    void ha_runtime_destroy(ha_runtime_t *runtime);

The exact public API and symbol export policy will be finalized in the ABI header milestone.

---

## 4. ABI and compatibility

### 4.1 ABI versioning

- Major changes may break binary compatibility.
- Minor changes may add optional fields, functions, or capabilities without changing existing field meanings.
- Consumers must check the runtime ABI version before using optional functions.
- Public structures begin with struct_size and abi_version where forward/backward extension is needed.
- The runtime must read only fields covered by the caller-provided struct_size.

### 4.2 Structure layout

C structure layout is a local ABI concern. It must not be serialized by copying raw structure bytes into IPC.

For local ABI structures:
- Use fixed-width types for values whose width is part of the ABI.
- Use size_t only for local buffer lengths and platform-sized values.
- Document pointer ownership, nullability, alignment, and lifetime.
- Do not reorder or repurpose released fields.

For IPC and persistent formats:
- Define each field's width and byte order explicitly.
- Encode/decode fields individually.
- Never send raw C structure memory as a protocol frame.

### 4.3 Error model

Errors use stable numeric codes. Platform-specific errors may be exposed as an optional diagnostic detail, but callers must not depend on raw errno values for portable control flow.

---

## 5. JavaScript engine abstraction (optional)

JavaScript is an optional execution capability, not a Runtime Core dependency.

### 5.1 Design

- The Core builds and runs with all JS support disabled.
- A JS Engine Adapter is an optional backend module.
- QuickJS is the first candidate/reference backend, not a mandatory dependency.
- Additional engines may be integrated later through the same adapter contract.
- The JS backend is not loaded unless explicitly enabled and requested.
- Build configurations targeting constrained RTOS devices may omit JS support entirely.

### 5.2 Frontend relationship and adapter contract

The frontend owns its rendering framework, input processing, presentation state, and any scripting engine. Runtime must not create or require a frontend engine merely to serve requests.

A frontend-specific Runtime Client Adapter translates host calls into HAIP requests and translates responses/events into the frontend's native data and callback model. The adapter is replaceable: the MiniApp adapter is the first X5 implementation; a future LVGL adapter is a separate implementation of the same host-neutral contract.

The adapter contract must provide:
- Connect/disconnect and authenticated app-session lifecycle.
- Service discovery and versioned RPC invocation.
- Async completion/event dispatch onto the frontend owner thread or event loop.
- Explicit buffer ownership and opaque Runtime handle management.
- Reconnect, timeout, cancellation, and Daemon-unavailable behavior.

Frontend-specific rules:
- Never access a frontend or JS context from a Runtime worker thread.
- Never pass engine-owned or UI-owned object pointers across IPC.
- Use copied/owned native data or explicitly managed opaque handles.
- Async completion must be marshalled back to the originating frontend's permitted callback/event thread.

The Runtime Core and HAIP protocol must not include MiniApp, Falcon, QuickJS, Vue, or LVGL headers or types.

### 5.3 Engine thread ownership

Each engine context has exactly one owner thread unless the engine explicitly documents a different safe model. Calls that touch engine values or context state must execute on that owner thread.

Worker threads may perform native work, but must post completion records back to the engine owner thread before resolving promises or invoking script callbacks.

### 5.4 Adapter responsibilities

A JS adapter may provide:
- Engine initialization and shutdown.
- Context creation/destruction.
- Script loading/evaluation.
- Native binding registration.
- Promise/task completion dispatch.
- Engine memory accounting hooks where supported.

The adapter must not leak engine-specific types into the public Runtime Core ABI.

---

## 6. Scheduler and threading

The scheduling model is hybrid: a lightweight event loop plus an optional worker pool.

### 6.1 Event loop

The event loop handles Runtime control events, service completion dispatch, timers, IPC readiness in daemon mode, and host callback dispatch.

The event loop must remain responsive. Blocking filesystem, network, or long-running native work must not run on the UI thread or the Core event-loop thread unless the operation is explicitly documented as bounded and non-blocking.

### 6.2 Worker pool

- Worker Pool is disabled by default.
- It is initialized only when a configured workload requires it.
- Worker count is configurable and bounded.
- Work queues are bounded.
- Queue-full behavior is explicit (HA_ERR_BUSY or documented backpressure).
- Worker threads are created on demand and can be shut down when idle if the platform supports it.
- Native modules must not create arbitrary private worker threads; they use Runtime Thread Service or declare a platform-specific requirement.

### 6.3 Thread services

Platform Adapter exposes thread, mutex, condition/event, queue, and timer primitives. Runtime services use those abstractions rather than directly depending on pthreads or RTOS-specific APIs.

### 6.4 Async operation contract

An async operation:
1. Validates arguments and permissions.
2. Acquires a bounded task slot and required memory budget.
3. Enqueues work or returns a documented immediate error.
4. Executes on the appropriate worker/service context.
5. Stores the result in Runtime-owned memory or a caller-provided buffer with a documented lifetime.
6. Posts completion to the originating event loop/host callback context.
7. Releases temporary resources.

Cancellation must be cooperative and documented per service. The runtime must not claim an operation was cancelled if the underlying platform call cannot be interrupted.

---

## 7. Memory and resource model

Low resource consumption is a core architectural constraint.

### 7.1 Memory domains

- **Core Memory:** runtime-wide structures.
- **Application Memory:** per-application accounting domain.
- **Engine Memory:** owned by an optional execution backend.
- **Temporary Memory:** short-lived request/response buffers.
- **Module Memory:** allocations attributed to a native module where tracking is available.

### 7.2 Allocator interface

All Core allocations pass through a Runtime allocator interface. Initial implementations may wrap the system allocator. Optional implementations may provide fixed pools, arenas, or bounded allocators.

The allocator interface must support allocate/free, optional resize, alignment where required, allocation failure reporting, optional per-domain accounting, and optional high-water statistics.

Memory pools are optional; they are not mandatory for every target.

### 7.3 Resource budgets

Applications and services may declare memory and task budgets. The runtime should reject or defer work when a budget or queue limit is exceeded rather than growing without bound.

### 7.4 Default low-footprint policy

The following are default policy choices, not measured guarantees:

| Feature | X5 Daemon deployment default |
|---|---|
| Runtime Daemon | Enabled; one manager instance |
| Frontend client IPC | Enabled; persistent Unix Domain Socket session |
| IPC encoding | Bounded JSON control messages |
| Bulk data | File handles / chunked data channel; shared memory optional later |
| JS Engine | Disabled / not loaded by Runtime |
| Worker Pool | Disabled until workload requires it; bounded when enabled |
| System modules | Static or dynamic, loaded on demand |
| Business services | Separate managed process by default |
| Module sharing | Shared service instance, not per-app library loading |
| Service lifecycle | On-demand start; idle reclamation |
| Allocator | Platform system allocator initially |
| Memory Pool | Optional |
| Log level | Warning |
| Task queues | Bounded |
| Network concurrency | Configurable and bounded |

Embedded builds remain available with Daemon, IPC, process manager, and optional services disabled. The previous preliminary 256 KiB minimal Embedded Core target remains a measurement target only; it is not a Daemon resident-memory budget or a verified result. Daemon, IPC, service processes, and modules must be measured separately on ARMv7.

### 7.5 No hidden runtime

### 7.5 No hidden runtime

A simple API call must not silently start a daemon, create a large worker pool, load a scripting engine, or initialize unrelated services. Initialization is explicit and observable.

---

## 8. Native module and service system

The Runtime distinguishes a module (an implementation/package unit) from a service (a discoverable, permission-checked runtime endpoint). Applications share services, not arbitrary in-process pointers or library globals.

### 8.1 Module placement classes

- **Daemon system module:** trusted module loaded into the Daemon for small, stable, widely shared capabilities.
- **Managed service package:** native business binary launched as an independent process and exposed through a service contract.
- **Static platform module:** compiled into constrained targets where dynamic loading is unavailable or undesirable.
- **Application-private module:** package-private implementation used only by its owning managed service; it is not automatically shared with other applications.

### 8.2 Service-based sharing

- The default sharing unit is a service instance, not a shared library mapping.
- The Service Manager maintains service identity, version, state, dependency references, active clients, and idle timestamps.
- Multiple authorized applications may connect to the same service instance.
- Service APIs are versioned and independent of implementation language.
- A service may internally use shared libraries, but clients never receive raw pointers or depend on its internal ABI.
- A service must declare whether it is singleton, per-app, or multi-instance. Shared system services are normally singleton; app-specific business services are normally one instance per installed app unless the manifest explicitly permits a different scope.

### 8.3 Loading and placement policy

- Static registration is preferred for constrained systems and Vela targets.
- Dynamic loading is optional and depends on Platform Adapter capabilities.
- Modules and services start on demand.
- Business services default to separate managed processes on X5.
- Daemon-resident placement requires an explicit Runtime trust policy and must not be selected solely by an untrusted package manifest.
- Dependencies are resolved and version-checked before activation.
- Unload/stop must wait for active calls, references, and in-flight tasks to quiesce.

### 8.4 Descriptor requirements

A module/service descriptor must include:
- Descriptor structure size and ABI major/minor.
- Stable module/service ID, version, and provided API version.
- Entry point or executable/package reference.
- Dependency list and version constraints.
- Required and provided capabilities.
- Placement preference and whether process isolation is required.
- Startup policy and idle timeout policy.
- Memory/task/resource requirements.
- Initialization, health, shutdown, and failure behavior.

The Service Manager owns service reference tracking. A service must not be stopped while it has active requests, dependent services, pinned handles, or declared background work.

## 9. Platform Adapter

The Platform Adapter isolates OS and RTOS facilities from the Core.

### 9.1 Adapter capability groups

Memory allocation; thread creation/join; mutex and event primitives; bounded message queues; monotonic clock and timers; filesystem; network; process management; dynamic library loading; IPC transport; logging.

Each group is independently optional where feasible.

### 9.2 Capability profile

At startup, the platform reports a capability profile. Example local ABI structure:

    typedef struct {
        uint32_t struct_size;
        uint32_t abi_version;
        uint8_t has_process;
        uint8_t has_dynamic_loading;
        uint8_t has_filesystem;
        uint8_t has_network;
        uint8_t has_threads;
        uint8_t has_mmu;
        uint16_t reserved;
        uint32_t max_applications;
        uint32_t memory_budget_bytes;
    } ha_platform_capabilities_t;

This is a local ABI structure, not a wire-format structure. Real platform limits may be unknown; unknown values must be represented explicitly rather than fabricated.

### 9.3 Linux / Buildroot

Linux implementation may use pthreads for thread primitives, Unix Domain Sockets for local IPC, fork/exec or an equivalent process API in the daemon host, dlopen only when dynamic module loading is enabled, and native filesystem/socket APIs behind service interfaces.

The Core itself remains independent of these APIs.

### 9.4 Vela / RTOS

- RTOS task primitives map to Runtime thread services.
- RTOS queues map to bounded Runtime queues.
- Static module registration is preferred.
- Process management and MMU capabilities must reflect the actual target.
- If the platform has no MMU/process isolation, applications share a protection domain unless the OS provides another documented mechanism.
- QuickJS or another engine must be validated on the actual toolchain and memory budget before being advertised as supported.

---

## 10. HyperApps IPC Protocol (HAIP)

HAIP is the default communication mechanism between frontend clients, the Runtime Daemon, and managed services on X5. MiniApp and a future LVGL frontend are clients of the same host-neutral protocol. Embedded mode uses direct in-process calls and does not serialize through IPC.

### 10.1 v0.1 encoding

- JSON payloads for small control, metadata, RPC, service discovery, lifecycle, and event messages.
- A fixed, versioned binary frame header with explicit field encoding and byte order.
- request_id for request/response correlation and cancellation.
- session_id for connection/session tracking.
- Authenticated peer identity is derived from OS/transport credentials, not from a client-supplied app_id.
- Message type, flags, payload length, and status/error fields.
- Protocol version and service API version are negotiated independently.

The header is a logical protocol definition. Implementations must encode fields individually; they must not transmit in-memory C structure bytes.

### 10.2 Framing

A frame consists of:

    [Fixed Header][UTF-8 JSON Payload]

The header defines protocol version, message type, flags, request/session identifiers, and payload length. Exact offsets, widths, and byte order must be specified in the protocol document before interoperability testing. Stream transports must handle partial reads/writes and multiple frames per read.

### 10.3 Message families

- hello / welcome: protocol negotiation and peer/session establishment.
- app.register / app.info: application registration and identity metadata.
- service.discover / service.start / service.stop / service.status: service lifecycle and discovery.
- rpc.request / rpc.response / rpc.cancel: service invocation and cancellation.
- event.subscribe / event.publish / event.unsubscribe: authorized application/service events.
- handle.open / handle.read / handle.write / handle.close: bounded file/data operations.
- error: stable Runtime status and optional diagnostic detail.

### 10.4 Limits

Initial configurable defensive defaults:

| Limit | Initial default |
|---|---:|
| Maximum control frame | 64 KiB |
| Maximum JSON nesting depth | 24 |
| Maximum concurrent requests per session | 16 |
| Request timeout | 30 seconds |
| Heartbeat interval | 30 seconds |
| Maximum event queue per subscriber | 64 events |

These are initial X5-oriented defaults, not universal platform requirements. The parser must reject oversized, malformed, deeply nested, or unsupported messages before unbounded allocation. Backpressure and queue-full behavior must be explicit.

### 10.5 Transports

- Linux/Buildroot Daemon: Unix Domain Socket, preferably SOCK_STREAM with length-prefixed frames.
- Peer identity: Linux socket credentials where supported, combined with Runtime-installed app registration and permission policy.
- Managed service channels: Daemon-mediated IPC initially; optional direct service channels may be added only after authorization/session setup.
- RTOS: platform queue or another native transport.
- Embedded: direct in-process dispatch; no IPC framing.

### 10.6 Bulk data channel

JSON is a control plane, not a bulk-data transport. Large file, image, audio, video, and archive payloads must not be Base64-encoded into JSON. v0.1 should provide file-handle and bounded chunked read/write operations. A later transport may use shared memory or descriptor passing where the platform supports it. Shared-memory setup, ownership, bounds, and lifetime must be explicit.

File copy/move and other operations where both endpoints are Runtime services should execute inside the service/Daemon side so data does not round-trip through a frontend client.

### 10.7 Application-to-application communication

Applications address services by stable service ID and API version, not by process ID or private socket path. The Runtime Broker validates caller identity and capability permissions before routing RPC or events. Event subscriptions are bounded and revocable. Application-to-application calls are logically direct but physically brokered in the initial implementation. Direct channels are a later optimization and must preserve Runtime authorization.

### 10.8 Security

- Authenticate peers using transport/OS identity where available.
- Bind sessions to validated installed-app identity.
- Do not trust a client-supplied app_id as authentication.
- Check capability permissions for every privileged operation and every service invocation.
- Validate package ownership, executable paths, and service dependencies.
- Apply frame-size, request-rate, concurrency, event-queue, and per-app resource limits.
- Reject unknown mandatory fields/message types and malformed frames.
- Close or quarantine peers that repeatedly violate protocol rules.
- Never expose unrestricted shell execution as a Runtime service.

---

## 11. Service APIs

Filesystem, network, storage, logging, application services, and other native operations are Runtime-managed services, not mandatory dependencies of the Core.

### 11.1 Service invocation model

A frontend client invokes a service using its stable service ID and API version. The Runtime resolves or starts the service, checks the caller's permissions, forwards a bounded request, and returns only the data required by the UI. Service implementation details and native pointers never cross IPC.

### 11.2 Filesystem service

The filesystem service provides root-scoped asynchronous operations, explicit file handles, bounded reads/writes, directory pagination, copy/move, and clear partial-I/O semantics. File handles are bound to the authenticated session/app and are invalidated or safely detached on disconnect. Large data is transferred through chunked operations or a dedicated data channel, not JSON Base64. Linux path traversal and symlink protection must use descriptor-relative operations where available.

### 11.3 Network service

The network service provides bounded request concurrency, shared connection reuse where appropriate, explicit timeout/cancellation, TLS verification through configured trust material, response-size limits, and streaming access for large bodies. Shared network services must isolate per-app credentials, cookies, and policy state.

### 11.4 Logging and event services

- Default log level: Warning.
- Debug/trace logs are opt-in and length-bounded.
- Sensitive credentials, cookies, tokens, and private content must not be logged.
- Event delivery is asynchronous, bounded, and permission-checked.
- Slow subscribers must not block publishers or the Daemon event loop.

---

## 12. Application package and manifest direction

A future application package may use the .har extension. The package format is not fully frozen in v0.1.

An application manifest should describe:
- Stable app ID, version, publisher/package identity, and required Runtime ABI.
- Optional frontend package reference(s), independent of the Runtime business package reference.
- Service declarations: stable service ID, API version, executable/module entry, instance scope, startup policy, idle timeout, and placement requirement.
- Dependencies on shared Runtime services/modules with version constraints.
- Required/provided capabilities and explicit permission requests.
- Storage roots, network permissions, and inter-app service/event permissions.
- Memory, task, IPC, and data-channel budgets.
- CPU architecture/ABI requirements (including ARM EABI hard-float where applicable).

Installation registers the app with Runtime, validates package metadata and binary compatibility, stages business binaries in Runtime-managed locations, resolves dependencies, and commits registration atomically. Uninstall removes app-owned binaries and registrations only after services stop and references are released; shared dependencies are retained while referenced. User data is not implicitly deleted or migrated.

The manifest is declarative metadata, not a substitute for Runtime permission checks. Frontend package references are optional and must not be treated as Runtime service dependencies. Package authenticity/signature verification and update transaction policy require a separate specification.

## 13. Build system and feature selection

CMake is the initial build system. The project must support both the X5 Daemon deployment and a minimal Embedded Core build.

Initial options (subject to refinement during implementation):

    option(HA_ENABLE_JS_ENGINE "Enable optional JS engine backend" OFF)
    option(HA_ENABLE_IPC "Enable HAIP protocol and transport" ON)
    option(HA_ENABLE_NETWORK "Enable network service" ON)
    option(HA_ENABLE_FILESYSTEM "Enable filesystem service" ON)
    option(HA_ENABLE_WORKER_POOL "Enable worker pool" OFF)
    option(HA_ENABLE_PROCESS_MANAGER "Enable daemon process manager" ON)
    option(HA_ENABLE_DYNAMIC_MODULES "Enable dynamic native modules" OFF)
    option(HA_BUILD_DAEMON "Build Runtime manager daemon" ON)
    option(HA_BUILD_EMBEDDED "Build Embedded compatibility runtime" ON)

Configuration rules:
- Disabling JS must not break Core or Daemon compilation.
- Disabling IPC must not break Embedded mode.
- Disabling process management must not break Core-only or Embedded builds.
- X5 release configuration enables Daemon, IPC, Linux process management, and required service backends.
- Embedded/minimal configuration disables Daemon, IPC, and process management.
- Enabling a service must fail clearly if its required platform capability is unavailable.
- Build options must not silently pull in unrelated dependencies.
- Cross-compilation toolchain files must be supported.
- The minimal Core and X5 Daemon configurations are separate CI targets.

## 14. Suggested repository layout

    HyperAppsRuntime/
    ├── CMakeLists.txt
    ├── README.md
    ├── LICENSE
    ├── include/hyperapps/
    │   ├── runtime.h
    │   ├── status.h
    │   ├── app.h
    │   ├── task.h
    │   ├── service.h
    │   ├── module.h
    │   ├── platform.h
    │   └── services/
    ├── src/
    │   ├── core/
    │   ├── scheduler/
    │   ├── memory/
    │   ├── app/
    │   ├── service/
    │   ├── module/
    │   └── ipc/
    ├── platform/linux/
    ├── platform/vela/
    ├── hosts/daemon/
    ├── clients/
    │   ├── common/
    │   ├── miniapp-bridge/
    │   └── lvgl-adapter/ (future frontend; optional)
    ├── services/
    │   ├── filesystem/
    │   └── network/
    ├── backends/js/quickjs/
    ├── tests/
    ├── docs/
    │   ├── architecture/
    │   ├── abi/
    │   ├── protocol/
    │   └── porting/
    └── .github/workflows/

Directories may be introduced incrementally; empty scaffolding is not a deliverable by itself.

## 15. Security and isolation model

- Process isolation is preferred on Linux when each application is launched as a managed process.
- Embedded applications share a process and therefore share its failure and protection domain.
- RTOS isolation claims must be based on actual MPU/MMU and OS facilities.
- Permissions are capability-based and checked at service boundaries.
- Paths, message sizes, allocations, queues, and concurrency are bounded.
- Dynamic modules are trusted native code in v0.1; dynamic loading is not a sandbox.
- A future signed package and module trust model requires a separate design.
- No service may expose arbitrary shell execution to applications.

---

## 16. Testing and validation

### 16.1 Core tests

- Runtime lifecycle and repeated create/start/stop/destroy.
- ABI size/version compatibility checks.
- Allocation failure and budget enforcement.
- Queue capacity and backpressure.
- Task completion ordering and cancellation behavior.
- Module dependency and unload/reference safety.
- Feature-disabled build matrix.

### 16.2 Platform tests

**Linux**
- Embedded smoke test.
- Daemon and Unix socket IPC integration.
- Managed process lifecycle.
- Dynamic module loading when enabled.
- Filesystem/network service tests.

**Vela**
- Cross-compilation.
- Static module registration.
- RTOS queue/thread/timer adapter tests.
- Memory and stack high-water measurement.
- Explicit capability-profile validation.

### 16.3 Performance measurements

Measure on target hardware rather than assuming desktop results:
- Minimal Core resident memory.
- Initialization time.
- Idle CPU usage.
- Per-task memory overhead.
- Queue latency under load.
- Worker stack and count.
- IPC frame parsing and dispatch overhead.
- Network concurrency and buffer high-water marks.

The 256 KiB Embedded Core figure is only a preliminary planning target until these measurements exist.

---

## 17. Migration and integration plan

### Phase 1 — Core and ABI foundation

Keep the existing C11 Core, allocator, status model, and lifecycle API small and portable. Stabilize ABI compatibility and host tests. No HyperFile business logic is moved into Core.

### Phase 2 — Daemon and HAIP control plane

Implement the Linux Daemon Host, Unix Domain Socket server, framed JSON protocol, peer identity, request correlation, and bounded client sessions. Daemon-first is the X5 integration path; Embedded remains a test/compatibility build.

### Phase 3 — App and Service Manager

Implement app registration, manifest validation, service discovery, dependency resolution, on-demand startup, process supervision, idle timeout, active-reference tracking, and clean shutdown. Application business services default to separate processes.

### Phase 4 — Shared services and data plane

Implement task service, root-scoped filesystem service, network service, file handles, chunked transfer, and later optional shared memory. Keep control JSON small. Runtime-internal copy/move operations must not route bulk data through MiniApp.

### Phase 5 — Frontend Client Adapter

Define a host-neutral client contract and implement the first MiniApp adapter for X5. The adapter connects to the Daemon, registers the installed app identity through a trusted mechanism, invokes services, and marshals async results to the MiniApp JS owner thread. Keep this adapter outside Core and service packages. A future LVGL adapter must implement the same contract and must not require changes to HAIP, Core, or business services.

### Phase 6 — HyperFile and other app migration

Move reusable native capabilities into Runtime-managed services. Keep app-specific routes, auth policy, AMR/package logic, UI content, and business policy in their owning apps. Migrate one service at a time and preserve compatibility until device parity is verified.

### Phase 7 — Optional backends and additional platforms

Add optional QuickJS only for concrete Runtime-managed script workloads. Port Core/service contracts to Vela/RTOS according to actual process, MMU, IPC, and dynamic-loading capabilities.

### Migration constraints

- HyperFile and other applications/frontends remain consumers, not Runtime dependencies.
- Do not migrate user data as part of Runtime introduction.
- Do not couple Runtime APIs or service contracts to any frontend's UI/navigation architecture.
- Do not bundle an application's business native libraries into its frontend package when that capability belongs in a Runtime service.
- Do not load untrusted application modules into the Daemon process.
- No arbitrary shell execution API.
- No unbounded queues or detached thread-per-request behavior.
- Core must not depend on HyperFile headers, IDs, paths, manifest formats, or business logic.
- Remove legacy native helpers only after target-side parity tests.

## 18. Development milestones and GitHub issue breakdown

Issues below are the execution plan; repository issues track implementation status.

### M0 — Core and target foundation

1. C11 Core baseline, public ABI, allocator, and lifecycle tests.
2. ARMv7 hard-float cross-compilation and ABI validation.
3. GCC/Clang CI plus minimal Embedded build.

### M1 — Daemon and IPC foundation

4. Linux Daemon bootstrap and single-instance lifecycle.
5. HAIP frame specification and bounded JSON codec.
6. Unix Domain Socket server/client, peer credentials, sessions, and request correlation.
7. IPC fuzzing, disconnect handling, backpressure, and resource limits.

### M2 — App and service management

8. Application manifest schema and registration.
9. Runtime package staging, validation, and atomic install/uninstall.
10. Service registry, discovery, API version negotiation, and dependency resolution.
11. Managed process supervisor and service health state.
12. On-demand startup, active-client tracking, idle reclamation, and restart policy.

### M3 — Shared service layer

13. Bounded task service and async completion.
14. Root-scoped filesystem service and file handles.
15. Chunked file data channel; shared memory remains a later optimization.
16. Network service with shared connection infrastructure and per-app credential isolation.
17. Service permission/capability enforcement.

### M4 — Frontend and inter-app integration

18. Host-neutral Runtime Client Adapter contract and MiniApp adapter (first X5 frontend); future LVGL adapter remains independently implementable.
19. Service-based RPC and bounded event bus for app-to-app communication.
20. HyperFile migration adapter and compatibility tests.
21. EPUB as an optional HyperFile business service.

### M5 — Modules, resource management, and platform portability

22. Trusted Daemon-resident system module policy.
23. Dynamic module/package ABI and dependency management.
24. Per-app/service memory, task, IPC, and data budgets.
25. Vela static-service profile and capability reporting.
26. ARMv7 device validation and performance/memory benchmarks.

### Recommended execution order

Do not start by moving all HyperFile native libraries. First prove the Daemon/HAIP path with a small service, then app registration and on-demand lifecycle, then shared filesystem/task services, then the first frontend adapter (MiniApp on current X5). Keep the minimal C11 Core build green throughout. The first X5 demo should show a frontend client connecting to the Daemon, requesting a service, and receiving a bounded response without loading that service's business library into the frontend process. A future LVGL frontend must reuse the same Runtime services and HAIP contracts.

## 19. Open decisions for later revisions

The following remain intentionally open until implementation evidence exists:

- Exact HAIP header offsets, message type registry, and JSON schemas.
- Exact service API and file-handle contract.
- Package signature, trust roots, and atomic update/rollback policy.
- Daemon privilege model, socket ownership, and peer-to-app identity binding.
- Per-service idle timeout defaults and behavior during active background tasks.
- Which low-risk shared primitives, if any, may run inside the Daemon process.
- Direct app-to-app channel optimization beyond initial Runtime Broker routing.
- Shared-memory transport requirements and measured benefit on ARMv7.
- ARMv7 Daemon resident-memory budget and per-service process overhead.
- Vela-specific process, memory protection, IPC, dynamic loading, and networking capabilities.

These decisions must be resolved through implementation evidence and target measurements, not assumptions.


## 20. Initial Service Manager API

The first host-neutral Service Manager implementation lives in `include/hyperapps/service.h` and `src/service/service.c`. It is independent of Unix sockets, process APIs, MiniApp, LVGL, and scripting engines.

- The host supplies a fixed-capacity array of service entries; the Core allocates no registry memory and creates no worker threads.
- Registration records a stable service ID, API version, execution class (`RESIDENT` or `PROCESS`), idle timeout, and host-provided start/stop/invoke callbacks.
- `PROCESS` is an execution-placement declaration only. The Core does not call `fork`, `exec`, or manage OS processes; a future Host Process Supervisor supplies those callbacks.
- Acquiring a stopped service invokes its start callback once. Further acquisitions share the same instance and increment its reference count.
- A service remains running while any acquired reference exists. Releasing the final reference records the idle start time.
- The host explicitly calls `ha_service_collect_idle(now_ms)`; eligible services are stopped after their configured idle timeout. No implicit timer or background thread is created.
- Invocation is synchronous and owner-thread-only in this initial API. Request/response buffers are borrowed for the call, and oversized callback responses are rejected.
- References contain a slot index and generation to reject stale handles after unregister/re-register.
- The API does not authenticate callers or authorize service capabilities. The Daemon must validate the HAIP session and service permission before acquire/invoke.
- Callback failures are surfaced to the host. A failed idle stop leaves the service registered and running so the host can retry collection later.

The initial API deliberately leaves service discovery over HAIP, version negotiation policy, asynchronous invocation, cancellation, dependency resolution, process supervision, and service health/restart policy for later milestones.


## 21. Initial Linux Process Supervisor

The Linux Host adapter in `include/hyperapps/process_supervisor.h` and `src/platform/linux/process_supervisor.c` provides bounded child-process lifecycle management. It is enabled only with `HA_ENABLE_PROCESS_MANAGER` on Linux and is not part of the portable Core.

- The host supplies a fixed-capacity slot array; the supervisor creates no thread and uses owner-thread-only calls.
- Process creation accepts an absolute executable path and a NULL-terminated argv vector. It calls `execv` directly; no shell or command-string parsing is exposed.
- Before start, the adapter checks that the path resolves to an executable regular file. This is a basic guard, not package authentication: the Daemon must validate publisher/package ownership, installation root, executable provenance, and policy before calling it.
- A close-on-exec error pipe reports immediate exec failure to the parent.
- `poll` uses `waitpid(WNOHANG)` to reap children and records normal exit codes or terminating signals.
- Stop requests send SIGTERM first; a later poll escalates to SIGKILL after the supplied grace period.
- Exited slots remain occupied until explicitly released. Generation-tagged handles reject stale references.
- This adapter does not yet implement UID/GID changes, supplementary groups, chroot/mount namespaces, seccomp, cgroups, resource quotas, stdout/stderr capture, restart policy, dependency ordering, or daemon crash recovery. It must not be described as a complete security sandbox.

The initial test exercises spawn, graceful stop, reap, status retrieval, stale-handle rejection, and invalid executable rejection. Production use still requires trusted install-root enforcement and device validation.


## 22. Initial Linux Runtime Daemon bootstrap

The optional Linux host executable is built with `-DHA_ENABLE_UNIX_SOCKET=ON -DHA_BUILD_DAEMON=ON`. It runs in the foreground and accepts `--runtime-root` and `--socket-path`; the socket must be a direct child of the runtime root.

- The default root is `/tmp/hyperapps-runtime-<effective-uid>`. The root must be owned by the effective user and have no group/other permission bits; the Daemon creates it with mode 0700.
- A `flock(LOCK_EX | LOCK_NB)` lock on `daemon.lock` enforces one active Daemon per runtime root.
- Socket preparation only removes a stale socket owned by the effective user after a failed connection probe and an inode recheck. Active sockets and non-socket paths are preserved.
- The listener is opened under umask 0077. The Daemon initializes Core, the bounded Service Manager storage, the Unix listener, and caller-owned connection buffers in deterministic order.
- SIGINT and SIGTERM request graceful shutdown. Client descriptors, listener path, Core runtime, and instance lock are released in reverse order.
- The process remains foreground; service autostart and worker creation are not performed.

This bootstrap intentionally **fails closed for all IPC clients** until the persistent installed-app registry and peer-credential-to-app identity mapping are implemented. It does not yet route RPC messages to services. The connection manager, Service Manager, and Daemon loop are lifecycle groundwork, not a usable application IPC endpoint.

The integration test starts the Daemon, verifies the socket appears, verifies a second instance is rejected, sends SIGTERM, and checks clean exit and socket removal. Linux host CI covers this behavior; X5 cross-build and device validation remain separate acceptance work.
