# HyperApps UI Extension Specification v0.1

Status: proposed optional renderer-backend ABI  
Scope: optional LVGL-backed renderer extension. This is not the HyperUI public application API; the renderer-neutral HyperUI contract is defined by APP-PLATFORM-ARCH-v0.2.

## 1. Goals and non-goals

This document specifies one possible LVGL renderer backend boundary only. It does not define HyperUI component semantics, the application-facing UI ABI, or the WASM UI programming model. Applications must target HyperUI; the Runtime may implement its rendering backend using LVGL.

The LVGL implementation is packaged as an optional extension, not linked into Runtime Core. Native HAR applications and WASM applications use one underlying UI service and one display-owning LVGL context.

This specification defines the first public C ABI boundary. It does not yet implement LVGL integration, a renderer, a display driver, or the WASM host imports.

## 2. Package and dependency boundary

Suggested package identity: `org.coratech.hyperapps.extension.lvgl`.

- Runtime Core knows only the extension descriptor and capability registry.
- The extension owns LVGL, its object tree, display/input adapters, tick source, and UI-owner thread.
- Platform adapters provide display flush, input read, monotonic tick, and optional acceleration.
- Native apps link against the public ABI header/import library and resolve the extension at runtime.
- WASM apps call equivalent versioned host imports. The host bridge translates guest-safe scalar/UTF-8 values and integer handles into the same service API.
- Core-only builds and targets without a supported display backend remain usable with this extension absent.

The extension must not make Runtime Core depend on LVGL headers, LVGL structs, or LVGL symbols.

## 3. ABI rules

The initial public header is `include/hyperapps/ui.h`.

- ABI is explicitly versioned (`HA_UI_ABI_VERSION_1`); extensions expose `ha_ui_extension_get_api_v1`.
- Every public structure starts with `struct_size` where forward-compatible sizing is relevant.
- Public objects are opaque 64-bit handles. Handles are scoped to an authorized client and become stale after deletion or client close.
- No LVGL pointers, allocator-owned pointers, C++ objects, or native addresses cross the WASM boundary.
- Strings are UTF-8 with explicit byte lengths; the callee validates encoding and applies configured size limits.
- Status codes distinguish invalid input, unavailable extension, permission failure, stale handles, queue saturation, and internal errors.
- The Runtime, not the app, establishes the authenticated app principal and creates the client context. An app-supplied package ID is never trusted as identity.

## 4. Threading and lifecycle

There is exactly one LVGL owner thread per display domain.

All object-tree mutations from Native and WASM callers are queued to that thread. No caller may invoke LVGL directly from an arbitrary thread. Events are dispatched back through each client's callback/host event queue, never by calling guest code on the LVGL thread.

The service must define bounded queue capacity and reject overload with `HA_UI_E_QUEUE_FULL`. Client close detaches callbacks and invalidates all client-owned handles. Extension shutdown first stops accepting requests, drains or cancels pending work, detaches clients, then destroys LVGL state and platform resources.

The v1 API is intentionally small: create basic objects, set text/position/size, delete, and receive events. Styling, layout, animation, image assets, focus/input policy, and display multiplexing will be added only through a compatible extension revision or a new ABI version.

## 5. Native and WASM adapters

### Native

The Native SDK exposes the C function table from `ui.h`. The Runtime supplies a client context only after authorization. The extension may be dynamically loaded or statically registered; both paths must resolve the same ABI.

### WASM

The WASM host bridge exposes equivalent operations using integer handles and bounded linear-memory buffers. It copies and validates guest memory before queueing work. Guest pointers are never retained after the host call returns. Callback delivery is converted into queued guest events and delivered only while the module is executing in its normal runtime context.

Both adapters route to the same client/handle registry and LVGL service. They must not create per-caller LVGL contexts.

## 6. Security and resource limits

- Every handle is checked against its owning authenticated client.
- Cross-client object access is denied unless a future explicit sharing capability is granted.
- Bound object count, text length, pending requests, event queue depth, image dimensions, and asset bytes.
- Do not accept arbitrary filesystem paths from WASM. Assets are resolved through authorized Runtime asset handles or a future FileKit capability.
- Platform driver access remains inside the extension/platform adapter.
- LVGL is not initialized and no display memory is reserved until the extension is enabled and a display backend is started.

## 7. Implementation milestones

1. **ABI baseline:** public header, extension descriptor/capability registration, ABI compatibility tests.
2. **Service skeleton:** client/handle registry, bounded command queue, single owner thread, fake backend tests.
3. **LVGL backend:** pinned LVGL version, Linux software/headless backend for CI, display/input adapter contract.
4. **Native adapter:** SDK wrapper and sample Native HAR.
5. **WASM adapter:** host imports and sample WASM app using the same service instance.
6. **Target ports:** platform-specific display/input/tick/acceleration adapters.

## 8. Acceptance tests

- Core-only build succeeds without LVGL installed.
- Extension-disabled runtime performs no LVGL initialization.
- ABI version mismatch and undersized structs fail safely.
- Two clients can create and update separate objects without cross-client handle access.
- Native and WASM test clients use the same service instance.
- Queue saturation, stale handles, client disconnect, callback detachment, and extension shutdown are covered.
- WASM tests prove that no host pointer is exposed or retained.

## 9. Current status

This commit establishes the public API contract only. The implementation and build integration remain subsequent milestones. Do not mark the feature complete until Native and WASM integration tests pass on the shared service.
