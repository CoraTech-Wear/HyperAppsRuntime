# HyperApps Application Platform Architecture v0.2

**Status:** Accepted architecture decisions; implementation baseline pending  
**Core language:** C11  
**Primary deployment:** Embedded Linux / Buildroot  
**Application package:** HAR

## 1. Accepted decisions

| Area | Decision |
|---|---|
| Application model | Native, WASM or hybrid; WASM replaces the legacy MiniApp execution model, Native remains first-class |
| UI framework | HyperUI, a Runtime-owned declarative component framework |
| UI rendering | Renderer/backend abstraction; no mandatory browser engine and no direct LVGL dependency in Core |
| WASM languages | Multi-language: any language that targets the supported Wasm Core profile and HyperApps ABI |
| Initial Wasm format | Wasm32 Core Module; Component Model is a later milestone |
| Native execution | Separate Runtime-managed process by default |
| Mixed applications | One HAR may contain a WASM app and Native process services |
| WASM engine | WAMR behind a private HyperVM adapter, subject to target validation |
| Interoperation | Versioned Module ABI: typed RPC, async completion, events, streams and opaque data handles |
| System capabilities | Permission-checked Hyper Host APIs and Runtime services |

These decisions replace MiniApp as the long-term application frontend. Existing MiniApp support, if retained during migration, is a compatibility adapter, not the target application model.

## 2. Product model

A HyperApps application may use a Native entry component, a WASM entry component, or both. WASM replaces the legacy MiniApp execution model and provides the portable application execution path. Native remains a first-class development mode for platform integration, existing native code and workloads where a process-native implementation is appropriate. Both modes use HyperUI for application UI.

A Native application is not required to embed a browser or implement a separate UI stack. It uses the Native HyperUI SDK, while a WASM application uses equivalent versioned Hyper Host imports. Both connect to the same Runtime-owned UI service and renderer backend.

A pure-WASM HAR, pure-Native HAR and mixed HAR are valid. A HAR declares one application entry component (WASM or Native), may include additional WASM components, and may include zero or more Native process services, UI resources, interface definitions, generated bindings, package metadata, hashes and signature.

## 3. Runtime architecture

1. **Application Manager:** validates installed package metadata, resolves the component graph, checks capabilities and coordinates lifecycle.
2. **HyperVM:** loads and runs Wasm Core modules through a replaceable engine adapter. It owns Wasm instances, guest-memory validation, host imports and execution quotas.
3. **Native Process Backend:** starts and supervises Native companions as separate processes. Trusted installer records, not app-supplied paths or identities, determine launch authority.
4. **Module Router:** resolves module IDs and interface versions, authorizes calls, correlates requests, routes responses/events and tracks availability.
5. **HyperUI:** owns the declarative UI model, component identity, layout, state invalidation, input/event dispatch and UI lifecycle.
6. **Renderer Backend:** translates HyperUI's renderer-neutral tree/commands into the device display implementation. LVGL may be one backend, but backend-specific objects are not exposed by HyperUI/Core.
7. **Runtime Services / Kits:** FileKit, NetKit, CryptoKit, ServiceKit and device capabilities. WASM and Native clients use the same authorization policy.
8. **HAIP / Data Transport:** bounded control messages plus negotiated binary channels or opaque handles for bulk data.

The UI service has a single owner context per display domain. UI mutations are queued to that context. UI events return to the application execution context; guest code is never called directly on the renderer thread.

## 4. HyperUI programming model

HyperUI is a declarative, component-based native UI framework. It is not HTML/CSS, a browser DOM, or an LVGL wrapper exposed directly to applications.

The public model includes stable component type IDs, opaque client-scoped handles, parent/child relationships, layout properties and constraints, text/image/theme resources, state updates, input focus, event delivery and page lifecycle.

The first component set should be small: screen, container, text/label, button, image, list/repeater, scroll container and input field. Advanced styling, animation and custom drawing are additive ABI capabilities.

Applications submit bounded, validated UI operations or tree updates. They never submit native pointers, renderer object pointers, arbitrary device paths or raw LVGL objects. Handles are scoped to the authenticated app client and invalidated when the client closes.

The UI ABI is language-neutral. C is the reference Native binding; Rust, C++ and other supported languages use SDK bindings over the same ABI. WASM modules access the same UI operations through permission-checked Hyper Host imports. Both adapters share the same UI service, handle registry and event model.

### 4.1 Layout and rendering

HyperUI owns layout semantics; a Renderer Backend owns rasterization and display integration. Layout must not depend on LVGL types or browser layout behavior. The initial layout model should support row/column flow, constraints, intrinsic sizing, scrolling, alignment and clipping. Backend limitations are exposed as capabilities.

### 4.2 UI events

Input events are queued and delivered to the owning Native or WASM application through its normal dispatch context. Events carry type, target handle, sequence/request ID and bounded typed payload. UI callbacks must not block the renderer thread. Stale handles and late events are rejected.

## 5. Multi-language WASM model

Multi-language means language-neutral at the package/runtime boundary, not that every compiler output is automatically supported.

A source language is supported when its compiler emits the pinned Wasm32 Core profile, obeys the HyperApps Host ABI and passes conformance tests. Initial SDK bindings prioritize C/C++ and Rust; other languages can be added without changing Runtime Core.

Initial profile: Wasm32 Core Modules; interpreter required; target-specific AOT optional; no mandatory JIT; threads/shared memory disabled initially; SIMD and other proposals enabled only per tested target; WASI optional and not the privileged system API. All system access goes through permission-checked Hyper Host APIs.

Package metadata records the module format and required feature profile. A .wasm extension alone does not imply Component Model support. Component Model execution is a later milestone; WIT may be used as an interface-description source before full Component Model execution is available.

## 6. Native process companion model

Native application entry components and Native companions run as separate managed processes by default, including components shipped in the same HAR. Runtime launches only verified executable artifacts selected from trusted installed-package records.

Each Native component declares component ID, executable artifact, target architecture, ELF ABI, libc baseline, shared-library dependencies, Native ABI version, exported interfaces, capabilities and resource/lifecycle limits.

No application Native code is loaded into the HyperVM process by default. In-process application modules are not part of this accepted model. Any future trusted extension mechanism requires a separate security review.

## 7. WASM ↔ Native Module ABI

All cross-component calls use the Module ABI. It is independent of WAMR, Native compiler, CPU architecture and UI renderer.

### 7.1 Interface description

Use a versioned, language-neutral IDL inspired by WIT. The first implementation can generate Wasm Core imports/exports and Native C function-table bindings without requiring Component Model execution. The initial typed-value wire encoding is specified in [MODULE-ABI-CODEC-v0.1](MODULE-ABI-CODEC-v0.1.md); it deliberately does not encode the full call envelope or replace HAIP framing.

An interface defines a fully qualified ID and semantic version, methods and typed parameters/results, error variants, async/cancellation behavior, events, stream/data-handle semantics, required capabilities and compatibility rules. Generated C bindings come first, followed by Rust and other language bindings.

### 7.2 Call directions

- **WASM to Native:** a Host API call submits a Module ABI request to Module Router. The router authenticates the caller, checks dependency and permission, then forwards it to the Native process over an authenticated HAIP channel.
- **Native to WASM:** Native sends a callback/event request to the router. The router verifies the target export and active instance, then queues invocation for the HyperVM execution context. It never calls guest code on an IPC or renderer thread.
- **WASM to WASM / Native to Native:** use the same router and authorization model; no direct cross-instance memory access.

The router never trusts an app identity supplied in a payload. It uses the authenticated Runtime session principal.

### 7.3 Call types

The ABI provides bounded synchronous calls only for declared non-blocking operations; asynchronous request/response with request IDs; cancellation and deadlines; one-way events and subscriptions; bounded streams; and opaque data handles for large payloads.

Blocking file, network, decoder or device work must not run on the HyperVM control/event thread or UI owner thread. Pending requests, queue depth, payload sizes and stream windows are bounded.

### 7.4 Memory and ownership

Wasm linear-memory pointers are never Native pointers. A Host call validates guest offsets and lengths, copies small values into host-owned memory and releases temporary buffers at call completion. Runtime never retains a guest pointer after returning from a Host call.

Large payloads use Runtime-owned opaque handles, bounded chunked channels or explicitly negotiated shared-memory objects. A handle identifies an object and rights, not a raw address. Shared memory is opt-in and defines ownership, access mode, maximum size, lifetime, revocation and synchronization. No shared mutable VM heap is permitted across processes.

### 7.5 Failure semantics

Errors distinguish invalid argument, interface not found, version mismatch, permission denied, unavailable/stopped, timeout, cancelled, resource limit, transport failure and internal error. Native process crash completes outstanding calls with an unavailable/crashed result and revokes channels/handles. WASM shutdown cancels pending calls and unregisters callbacks.

## 8. HAR package and manifest

A HAR may include multiple execution artifacts. Illustrative manifest:

~~~json
{
  "schema_version": 1,
  "package": { "id": "org.example.reader", "version": "1.0.0" },
  "application": {
    "component": "app",
    "format": "wasm-core",
    "entry": "wasm/app.wasm",
    "ui": { "framework": "hyperui", "abi": 1, "entry": "ui/app" }
  },
  "components": [
    {
      "id": "app", "type": "wasm", "artifact": "wasm/app.wasm",
      "interfaces": { "imports": ["org.example.decoder@1"], "exports": ["org.example.reader.api@1"] },
      "capabilities": ["ui.create", "storage.read"]
    },
    {
      "id": "decoder", "type": "native-process", "artifact": "native/<target>/decoder",
      "interfaces": { "exports": ["org.example.decoder@1"] },
      "capabilities": ["media.decode"]
    }
  ]
}
~~~

The target token above is illustrative package-manager metadata, not a literal path to trust. Installer resolves it only against a signed artifact/target table. Paths are normalized and confined to the package root.

A pure-WASM app omits the Native component. UI metadata references HyperUI resources; it does not embed a browser or require an existing MiniApp runtime.

## 9. Security and resource policy

- Default deny for capabilities and module dependencies.
- Verify package signatures and content hashes before activation.
- Select executable artifacts from trusted installer records, never app-supplied launch paths.
- Derive module identity from authenticated Runtime sessions.
- Authorize every call against caller, target interface, method and declared capability.
- Scope HyperUI handles to clients and validate them robustly.
- Validate guest pointers, lengths, UTF-8, numeric ranges and handle ownership.
- Keep Native companions process-isolated.
- Account for Wasm memory/fuel, pending calls, queues, streams, UI objects, image dimensions, Native process resources and package resources.
- Wasm sandboxing does not replace OS process isolation or Runtime authorization.

## 10. Compatibility and migration

Existing MiniApp frontend is a migration/compatibility path only and must not dictate the new application ABI. Existing Runtime services and HAIP remain reusable.

The existing LVGL-specific UI extension proposal is not the HyperUI API. LVGL may become one Renderer Backend after the renderer-neutral HyperUI contract and tests exist. Existing include/hyperapps/ui.h must not be treated as the final HyperUI public API without a deliberate compatibility review.

The HyperVM Core Module plan remains the execution foundation, but its frontend wording and Native extension assumptions are subordinate to this document: Native application companions use separate processes and the Module ABI.

## 11. Implementation milestones

1. **Architecture freeze:** publish this decision record; reconcile README and v0.1 docs; define ABI ownership and test strategy.
2. **Module ABI v0.1:** IDL grammar, type system, version negotiation, request IDs, errors, async/event semantics, generated C bindings, codec and conformance tests.
3. **HyperUI ABI v0.1:** renderer-neutral component tree, handles, layout subset, event queue, client lifecycle and fake/headless renderer tests.
4. **HyperVM host bridge:** Wasm Core engine adapter, Host API registration, guest-memory validation, async completion and HyperUI imports.
5. **Native process bridge:** trusted launch registration, authenticated module channels, Native SDK stubs and process-exit revocation.
6. **Mixed-app integration:** sample HAR with a WASM HyperUI app and Native process service; test both call directions, crash/restart, cancellation and permissions.
7. **Target validation:** WSL/Linux CI, ARMv7/glibc 2.23, E7Pro/uClibc and target memory/performance profiling.

No milestone is complete solely because headers or design documents exist. Report implementation and device-validation status separately.

## 12. Acceptance criteria for the first mixed-app milestone

- A pure-WASM application starts without a MiniApp frontend.
- A pure-Native application starts as a managed process and creates/updates HyperUI components through the Native SDK.
- A WASM application creates and updates HyperUI components through Host imports.
- UI input events return to the correct Native or WASM application dispatch context.
- WASM calls a Native process service through Module Router.
- Native invokes an exported WASM callback through the router.
- Neither side receives the other's raw pointers or internal engine structures.
- Unauthorized calls, stale handles, oversized payloads and version mismatches are rejected.
- Native process exit revokes its channel and completes outstanding calls safely.
- Core-only builds remain independent of a specific renderer and Wasm engine.
- The same ABI tests run on host CI and supported embedded target toolchains.