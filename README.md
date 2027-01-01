# HyperAppsRuntime

A lightweight, service-oriented application runtime built around a portable C11 Core. The accepted application direction is **WASM + HyperUI**: WASM replaces MiniApp as the long-term application model, while optional Native companions run as separate managed processes and communicate through the versioned Module ABI. On Youdao X5, deployment remains Daemon-first with local IPC.

The Core does not require a JavaScript engine, browser engine, or a specific renderer. HyperUI owns the renderer-neutral component model, layout semantics, input/event lifecycle and application UI contract. Renderer backends are replaceable; LVGL may be one backend, not the public application API. Existing MiniApp support is a migration/compatibility path only.

## Architecture direction

- **Daemon-first on X5:** one HyperAppsRuntime manager process, with Unix Domain Socket IPC.
- **Hybrid isolation:** trusted lightweight system modules may be Daemon-resident; application business services default to separate managed processes.
- **Service-based sharing:** multiple authorized apps reuse a service instance rather than each loading a copy of its business native library.
- **On-demand lifecycle:** services start when requested and are reclaimed after an idle period only when no active work or references remain.
- **Native and WASM applications:** pure-WASM, pure-Native and mixed HARs are valid; both Native and WASM use HyperUI.
- **Control/data separation:** bounded JSON messages carry control and metadata; file handles and chunked channels carry bulk data.
- **Portable Core:** C11, explicit allocator, bounded queues, optional platform services, no HyperFile dependency.

Embedded mode remains available for tests, development, and constrained targets; it is not the primary X5 deployment model.

## SDK Kits

The initial HyperApps SDK capability surface is defined in [SDK Kits Specification v0.1](docs/architecture/SDK-KITS-SPEC-v0.1.md): FileKit, NetKit, CryptoKit, and CredentialKit. Kits are frontend-independent and usable by Native HAR apps without HyperVM; Runtime services enforce app identity and permissions.

## Execution engine direction

HyperVM is the WASM execution subsystem. The initial engine is WAMR behind a private adapter, with Wasm Core Modules first and Component Model execution staged separately. HyperUI is the standard application UI API. Native companions run in separate processes and interoperate with WASM through the Module ABI. See [Application Platform Architecture v0.2](docs/architecture/APP-PLATFORM-ARCH-v0.2.md) and [HyperVM Wasm Architecture Specification v0.1](docs/architecture/HYPERVM-WASM-SPEC-v0.1.md).

## Current implementation status

- C11 static Core library.
- Versioned status and lifecycle API.
- Pluggable allocator interface.
- Bounded host-neutral C Client SDK with request correlation, cancellation, disconnect completion, and owner-thread callback contract.
- HAIP v0.1 four-byte big-endian length-prefix framing helpers.
- Portable HAIP JSON envelope codec with bounded JSON/depth and UTF-8 validation.
- Host-supplied trusted-peer session gate with session-ID enforcement.
- Optional Linux nonblocking Unix Domain Socket stream primitives with incremental partial-frame send/receive and SO_PEERCRED PID/UID/GID retrieval.
- Optional Unix listener lifecycle API: bind/listen without replacing existing paths, accept nonblocking close-on-exec clients, and inode-checked cleanup.
- Bounded poll-driven HAIP connection manager with per-client RX/TX buffers, SO_PEERCRED identity resolver, secure-session-ID callback, hello/welcome gate, and request callback dispatch.
- Host-neutral bounded Service Manager API with shared service instances, reference tracking, synchronous dispatch, and explicit idle reclamation.
- Trusted app registry file loader (v1 format): strict schema, owner/permission/symlink/size checks, safe single-descriptor read and unit tests. See [App Registry File Format](docs/architecture/APP-REGISTRY-FORMAT-v0.1.md).
- Optional Linux Process Supervisor with argv-only execution, bounded child slots, graceful-stop escalation, and explicit child reaping.
- Optional Linux `hyperapps-runtime` foreground Daemon bootstrap with a single-instance lock, private runtime directory, stale-socket handling, signal shutdown, and bounded HAIP connection loop.
- Connection manager tests cover peer identity resolution, handshake, request dispatch, and response framing.
- Listener tests cover occupied-path preservation, accept flags, peer credentials, normal cleanup, and replacement-path preservation.
- Fake-transport Client SDK unit tests plus Core lifecycle tests.
- GCC/Clang CI build and test workflow, including the minimal-feature configuration.
- HAIP connection slots now expose owner-thread close notifications for explicit close, EOF, protocol, send, receive and poll failures.
- The Linux Daemon can load an installer-protected app registry through `--app-registry-root`, `--app-registry-file`, and `--registry-trusted-uid`; missing or invalid registry configuration remains fail-closed.
- GitHub Actions publishes a labeled E7Pro ARMv7 deployment artifact with `build-info.json`, `manifest.json`, and binary SHA256 metadata. This remains `NOT DEVICE VERIFIED` until actual E7Pro execution.
- The `E7Pro uClibc Target Build` workflow downloads the same pinned Bootlin uClibc-ng toolchain used by `CoraTech-Wear/hyperfile-e7pro`; it does not substitute the generic Ubuntu ARM glibc toolchain.
- Native HAR v0.1 manifest, find/install/update/uninstall primitives and unit coverage are implemented in the `feature/native-runtime-v0.1` branch. Full launcher, signature, process and daemon integration remain in progress.
- Architecture Specification, Client SDK/HAIP boundary document, and HyperFile migration plan.

The trusted app registry **file loader** is implemented, but it is not wired into the Daemon yet; service-level authorization, client connect/reconnect lifecycle, request routing, task service, filesystem/network services, and HyperUI renderer and host adapters are **planned and not yet implemented**. The optional Linux Daemon is currently bootstrap/lifecycle groundwork, not a usable application IPC endpoint: it deliberately rejects all clients until trusted installed-app identity mapping and authorization are implemented. See the GitHub issues for executable milestones.

## Build

    cmake -S . -B build -DHA_BUILD_TESTS=ON
    cmake --build build
    ctest --test-dir build --output-on-failure

See [Architecture Specification](docs/architecture/SPEC-v0.1.md) and [HyperFile Native Migration Plan](docs/migration/HYPERFILE-NATIVE-MIGRATION.md).
