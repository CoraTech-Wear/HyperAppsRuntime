# HyperVM Architecture Specification

**Version:** 0.1  
**Status:** Proposed implementation baseline  
**Execution format:** WebAssembly  
**Initial engine:** WebAssembly Micro Runtime (WAMR)  
**Core language:** C11  
**Repository:** CoraTech-Wear/HyperAppsRuntime

> **Architecture note:** Application-model decisions in [APP-PLATFORM-ARCH-v0.2](APP-PLATFORM-ARCH-v0.2.md) supersede conflicting v0.1 frontend and Native-extension assumptions. HyperVM remains the Wasm Core execution subsystem; Native application companions run as separate managed processes and interoperate through the Module ABI. HyperUI, not MiniApp or an LVGL-specific API, is the target application UI contract.

## 1. Purpose

HyperVM is the WebAssembly execution subsystem for HyperAppsRuntime. It provides a frontend-independent environment for application components compiled from multiple source languages.

HyperVM is not a new instruction set or a replacement process manager. WebAssembly Core is the primary portable execution format. WAMR is the initial engine behind a HyperVM-owned adapter. HyperVM supplies product-level integration: component lifecycle, host capabilities, resource policy, Native extensions, and Runtime service bridging.

### 1.1 Confirmed decisions

| Area | Decision |
|---|---|
| Execution format | WebAssembly |
| Initial engine | WAMR |
| Core Module | First implementation priority |
| Component Model | Architecture support; execution is a later milestone |
| Core language | C11 |
| Execution | Interpreter first; optional target-specific AOT |
| Source languages | Multiple languages compiling to Wasm |
| System access | Versioned Hyper Host API |
| Process/service lifecycle | HyperAppsRuntime |
| Installation/dependency resolution | HyperAppsPlatform |
| Isolation | Process by default; hybrid placement under Runtime policy |
| Shared modules | Runtime-managed services |
| Service lifecycle | On-demand with idle reclamation |
| Control IPC | Existing HAIP JSON control protocol |
| Bulk data | Handles / bounded binary channels, not Base64 JSON |

### 1.2 Goals

- Run portable Wasm Core Modules on embedded Linux targets.
- Keep the Runtime and HyperVM integration in C11.
- Avoid coupling application packages to MiniApp, Vue, LVGL, or a specific frontend.
- Expose system operations through permission-checked Host APIs implemented by HyperAppsRuntime.
- Support memory, execution, and pending-request quotas.
- Allow optional Native extensions without making them mandatory.
- Preserve a path to WebAssembly Component Model and WIT.
- Keep WAMR replaceable behind a private engine adapter.

### 1.3 Non-goals for v0.1

- Designing a proprietary bytecode or instruction set.
- Implementing a new Wasm engine.
- Requiring Component Model execution for the first usable release.
- Requiring JIT.
- Exposing unrestricted POSIX, shell, or filesystem access to Wasm modules.
- Treating Wasm sandboxing as a complete OS security boundary.
- Requiring a compiler toolchain on target devices.
- Sharing mutable VM heaps across application processes.

## 2. Layering and responsibilities

### 2.1 HyperAppsPlatform

Platform owns package acquisition and installation:
- Verify package signatures and content hashes.
- Resolve package and component dependencies.
- Select compatible Core Wasm or target-specific AOT artifacts.
- Stage, atomically activate, update, and roll back packages.
- Register installed components with HyperAppsRuntime.

### 2.2 HyperVM

HyperVM owns execution integration:
- Initialize and configure the selected Wasm engine.
- Load, validate, instantiate, invoke, and unload Core Modules.
- Register and resolve Hyper Host API imports.
- Enforce per-instance memory and execution policies where supported.
- Bridge asynchronous Host API requests and completions.
- Track module/instance lifecycle and errors.
- Provide Host API and Module ABI bridges to Runtime-managed Native companion processes; do not load untrusted application Native code into the HyperVM process.
- Define the Component Model integration boundary.

### 2.3 HyperAppsRuntime

Runtime remains the system manager:
- Process creation, supervision, termination, and health policy.
- Service discovery, authorization, and idle lifecycle.
- HAIP sessions and IPC routing.
- Filesystem, network, storage, and device operations.
- Resource accounting and platform-specific enforcement.
- Bulk-data handles and bounded transfer channels.

HyperVM must not duplicate the Runtime process manager, service manager, or platform I/O implementations.

### 2.4 Application UI

HyperUI is the target renderer-neutral UI framework used by WASM applications. Renderer backends are replaceable and may include LVGL. The legacy MiniApp frontend is a migration/compatibility path, not the target application model. See APP-PLATFORM-ARCH-v0.2 for the accepted application and UI architecture.

## 3. Execution model

### 3.1 Core Module first

The first executable format is the standard WebAssembly Core Module (.wasm). A component is loaded into a Runtime-managed process or an explicitly trusted in-process placement selected by Runtime policy.

1. Platform installs and verifies the package.
2. Runtime resolves component identity, dependencies, and permissions.
3. HyperVM selects the Core Wasm artifact or a compatible AOT artifact.
4. HyperVM asks the engine adapter to load and instantiate the module.
5. Host imports are bound to permission-checked Hyper Host API functions.
6. Runtime starts the component and routes authorized requests.
7. On stop/unload, HyperVM releases instances, module state, and handles.

### 3.2 Engine abstraction

No public HyperVM header may expose WAMR-specific types. All WAMR calls stay under src/hypervm/engine/wamr/.

The private engine adapter covers:
- Engine initialization and shutdown.
- Module validation, loading, and unloading.
- Instance creation and destruction.
- Export lookup and function invocation.
- Linear-memory access through checked helpers.
- Trap/error translation.
- Engine feature and build-profile reporting.

The adapter must not promise capabilities the selected WAMR build does not provide. Unsupported operations return an explicit NOT_SUPPORTED status.

### 3.3 Instance and process isolation

- A normal application component runs in its own Runtime-managed process by default.
- Multiple modules may share one process only when they belong to the same trusted application/service isolation domain and policy allows it.
- Separate processes do not share VM heaps.
- Cross-process communication uses Runtime RPC/events and data handles.
- Embedded/in-process mode is for trusted modules and tests; it is not a security boundary.

## 4. WebAssembly profiles

### 4.1 Initial Core profile

The first profile is a conservative Wasm32 profile:
- Core Module, 32-bit linear memory, imports and exports.
- Functions, tables, globals, and structured control flow.
- Bulk memory only when enabled and tested in the selected WAMR build.
- Other proposals are opt-in only after compatibility tests.

Initial defaults:
- Memory64: disabled.
- Shared memory and Wasm threads: disabled.
- JIT: disabled.
- SIMD: profile-dependent; do not assume availability across ARMv7 and ARM64.
- WASI: optional compatibility layer, not the primary system API.
- Core interpreter: required.
- AOT: optional and target-specific.

A feature is supported only when the pinned WAMR revision, build configuration, toolchain, and CI tests all support it.

### 4.2 Component Model

The architecture supports two package formats:
- wasm-core: executable Core Module.
- wasm-component: WebAssembly Component Model artifact.

Component Model work is staged:
1. v0.1 defines component metadata, WIT source storage, interface versioning, and package dependency semantics.
2. A later milestone evaluates upstream WAMR Component Model support at a pinned revision.
3. Execution is enabled only for the subset that passes tests for component parsing, instantiation, Canonical ABI, resource handling, and error propagation.

Do not infer Component Model support from a .wasm extension. Identify the binary format and manifest declaration explicitly. Do not claim full support until required functionality is tested. If upstream support is incomplete, keep Component execution disabled rather than silently converting components with lossy semantics.

### 4.3 WIT

WIT is the preferred interface description format for future Component Model components. For Core Module v0.1, Host imports use a versioned Hyper Host ABI and generated bindings. WIT definitions may be stored alongside Core modules as forward-compatible interface documentation, but they do not imply Component Model execution.

## 5. Hyper Host API

Wasm modules must not receive unrestricted operating-system access. System capabilities are exposed through versioned, permission-checked imports.

Initial namespaces:
- hyper:log — structured logging.
- hyper:storage — application-scoped key/value and persistent data.
- hyper:fs — permission-scoped file handles and operations.
- hyper:net — authorized network requests.
- hyper:service — Runtime service discovery and calls.
- hyper:ipc — authorized messaging where direct service APIs are insufficient.
- hyper:timer — timer registration and cancellation.
- hyper:device — read-only device capability information.

The exact Core Module import ABI is versioned independently from the WAMR version. Host functions validate all Wasm pointers, offsets, lengths, encoding, handles, and permissions before accessing host memory or Runtime services.

### 5.1 Async operations

Blocking filesystem/network operations must not run on the VM event/control thread. v0.1 uses request IDs and completion events:
1. Wasm calls a non-blocking Host function.
2. HyperVM validates and submits a request to HyperAppsRuntime.
3. Runtime performs I/O using its bounded worker/event facilities.
4. Runtime returns a completion correlated by request ID.
5. HyperVM makes the result available to the suspended logical operation or callback.

The first implementation may expose explicit poll/continuation functions rather than depending on Wasm stack-switching or async proposals. Do not create one OS thread per Future. Pending requests are bounded and cancelled on instance shutdown.

### 5.2 Bulk data

JSON HAIP messages carry bounded control metadata only. Large buffers use Runtime-owned file handles, chunked channels, or another negotiated binary transport. Do not Base64 large file/media payloads into JSON.

## 6. Memory and execution policy

Every component declares requested limits; Runtime policy decides effective limits. Example manifest fields:

~~~json
{
  "limits": {
    "wasm_memory_pages": 128,
    "max_pending_host_calls": 32,
    "max_call_depth": 128
  }
}
~~~

Values are illustrative, not device-wide guarantees.

Track at least:
- WAMR engine and module metadata.
- Wasm linear memory.
- HyperVM allocations and handles.
- Native extension allocations where measurable.
- Host API buffers and outstanding requests.
- Runtime IPC/data-channel buffers.

Wasm linear-memory limits do not cap total process RSS. Runtime/OS-level process limits remain necessary. Quota exhaustion must return a defined error or terminate the isolated component according to policy; it must not corrupt other components.

## 7. Native extensions

Native code remains an optional escape hatch for hardware access, existing C libraries, and measured performance-critical workloads.

- Native extensions are architecture/libc/ABI-specific.
- Each extension declares CPU architecture, ELF ABI, libc baseline, HyperVM Native ABI, dependencies, exports, and required capabilities.
- Native extensions use stable opaque handles and versioned function tables.
- They must not access WAMR internal structures or retain raw pointers into Wasm linear memory beyond a documented call lifetime.
- Untrusted or third-party Native extensions run in a separate managed process; in-process loading is restricted to trusted platform components.
- A pure Wasm component remains installable without any Native artifact.

## 8. Package and manifest model

A package may contain Core Wasm modules, future Component Model artifacts, Native variants, resources, and signatures.

Example:

~~~json
{
  "schema_version": 1,
  "package": {
    "id": "org.hyperapps.example",
    "version": "1.0.0"
  },
  "components": [
    {
      "id": "main",
      "format": "wasm-core",
      "entry": "components/main/main.wasm",
      "deployment": {
        "mode": "process",
        "lifecycle": "on-demand"
      },
      "capabilities": ["storage.read"]
    }
  ]
}
~~~

Deployment mode is independent from execution format:
- embedded: trusted in-process execution.
- process: isolated managed process.
- service: Runtime-managed shared service.

Lifecycle policy is Runtime-owned. Shared service lifecycle follows the established on-demand/idle model.

The package manager verifies signatures and hashes, resolves dependencies, validates runtime ABI and capabilities, stages files, and atomically activates the package. Failed updates leave the previous active version usable.

## 9. AOT and portability

The portable distribution artifact is Core Wasm. AOT is an optional derived artifact generated for a specific target and exact WAMR build profile.

AOT compatibility metadata includes:
- CPU architecture and relevant CPU feature requirements.
- OS/ABI and libc baseline where applicable.
- WAMR revision and AOT format compatibility.
- WAMR build options and enabled Wasm features.
- Compiler/toolchain identity where required.

Never load an AOT artifact solely because its filename matches the CPU architecture. Verify metadata and integrity. If incompatible, fall back to the original Core Wasm module.

Target profiles initially include ARMv7 and AArch64 Linux/Buildroot. Device-specific glibc versions are build/deployment constraints, not part of portable Wasm module identity.

## 10. Security

Security is layered:
1. Wasm validation and linear-memory isolation.
2. HyperVM Host API capability checks and quotas.
3. HyperAppsRuntime process/service isolation and caller authorization.
4. Linux permissions and resource controls.

Required checks include module validation, import allowlists, pointer/length bounds, integer overflow checks, handle ownership, request quotas, cancellation, and Native extension trust policy.

Wasm sandboxing is not a substitute for process isolation. Host functions are part of the trusted computing base and validate every input.

## 11. Repository layout

Proposed layout within HyperAppsRuntime:

~~~text
include/hyperapps/hypervm/
  hypervm.h
  engine.h
  module.h
  host_api.h
  policy.h
src/hypervm/
  hypervm.c
  module.c
  policy.c
  host_api.c
  async_bridge.c
  engine/
    engine.c
    wamr/
      wamr_engine.c
      wamr_module.c
      wamr_instance.c
      wamr_host.c
tests/hypervm/
  test_engine.c
  test_module.c
  test_host_api.c
  fixtures/
third_party/wasm-micro-runtime/
docs/architecture/
  HYPERVM-WASM-SPEC-v0.1.md
~~~

The WAMR source integration mechanism (submodule, vendored source, or pinned FetchContent archive) must keep offline/reproducible cross-builds possible. Do not fetch an unpinned upstream main branch during a normal device build.

## 12. Build integration

HyperVM is an optional Runtime feature:
- HA_ENABLE_HYPERVM defaults OFF until engine and tests are integrated.
- HA_HYPERVM_ENGINE_WAMR selects the initial backend.
- HA_HYPERVM_WASM_INTERP enables the interpreter.
- HA_HYPERVM_AOT is optional and requires a matching toolchain.
- HA_HYPERVM_COMPONENT_MODEL remains OFF until the selected implementation passes its conformance gate.

The base Runtime Core and Daemon continue to build without WAMR. WAMR options are centralized in one build profile; feature macros are not scattered across HyperVM source files.

## 13. Testing and acceptance

Minimum tests:
- Build WAMR and HyperVM on host Linux.
- Load and execute a minimal Core Wasm module.
- Validate malformed modules and reject invalid imports.
- Exercise Host API bounds and permission checks.
- Test module/instance create, invoke, trap, unload, and repeated lifecycle.
- Test asynchronous completion, cancellation, disconnect, and shutdown.
- Test quota enforcement and memory accounting.
- Test package metadata and AOT compatibility fallback.
- Cross-compile ARMv7 and AArch64.
- Run on actual target devices before claiming device support.

Benchmark Native C, WAMR interpreter, and WAMR AOT for startup, module load, integer/function workloads, JSON, strings, Host API calls, I/O, peak RSS, and long-running stability. No performance claim is accepted without recorded measurements and build-profile details.

## 14. Milestones

| Milestone | Scope | Exit criteria |
|---|---|---|
| M0 Specification | This document, ABI and manifest decisions | Interfaces reviewed and frozen for MVP |
| M1 Engine bootstrap | Pin WAMR, build option, adapter, Hello World | Host CI executes Core Wasm |
| M2 Module lifecycle | Loader, validation, instance, traps, unload | Lifecycle tests pass |
| M3 Host API | Registry, log/storage first, permission checks | Wasm calls Runtime-backed Host API |
| M4 Async and IPC | Request correlation, completion, cancellation | No blocking I/O on VM control thread |
| M5 Platform integration | Component metadata, Runtime process/service lifecycle | Runtime manages a Wasm component |
| M6 Device profiles | ARMv7/AArch64, quotas, benchmarks | Cross-build and device test reports |
| M7 Component Model | WIT and Component Model execution | Conformance gate passes for declared subset |
| M8 AOT and Native bridge | Target AOT cache, Native ABI | Compatibility and security tests pass |

## 15. Initial GitHub task breakdown

Create focused issues in this order:
1. Pin WAMR revision and define reproducible build integration.
2. Add optional HyperVM CMake feature and engine abstraction.
3. Implement WAMR engine initialization and Hello World test.
4. Implement Core Module load/validate/instantiate/invoke/unload lifecycle.
5. Define Hyper Host API ABI and capability registry.
6. Implement bounded async Runtime request/completion bridge.
7. Integrate component metadata and Runtime process/service lifecycle.
8. Add ARMv7/AArch64 build profiles and device benchmarks.
9. Evaluate Component Model support against the pinned WAMR revision.
10. Add optional AOT and Native extension support after the interpreter MVP is stable.

## 16. Compatibility and change control

- HyperVM version, Wasm feature profile, Hyper Host ABI, package schema, and WAMR revision are separately versioned.
- Updating WAMR runs the complete HyperVM test suite and re-checks enabled proposals.
- An engine upgrade must not silently change the supported Wasm feature profile.
- Public HyperVM headers must not expose WAMR headers or structures.
- Component Model and AOT remain optional capabilities; Core Wasm remains the portable fallback.
