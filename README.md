# HyperAppsRuntime

A lightweight, frontend-independent, service-oriented application runtime built around a portable C11 Core. On Youdao X5, the target deployment is **Daemon-first**: the current MiniApp frontend keeps its UI and JavaScript host, while Runtime-managed native business services are installed, started on demand, and accessed through local IPC. A future LVGL frontend should use the same Runtime services and protocol through a separate adapter.

The Core does not require a JavaScript engine or any UI framework. Each frontend owns its own rendering, input, navigation, and presentation lifecycle: MiniApp/Vue today, potentially LVGL later. Frontend-specific bridges are replaceable adapters; Runtime provides app registration, service discovery, native business execution, shared services, IPC, and resource management as these components are implemented.

## Architecture direction

- **Daemon-first on X5:** one HyperAppsRuntime manager process, with Unix Domain Socket IPC.
- **Hybrid isolation:** trusted lightweight system modules may be Daemon-resident; application business services default to separate managed processes.
- **Service-based sharing:** multiple authorized apps reuse a service instance rather than each loading a copy of its business native library.
- **On-demand lifecycle:** services start when requested and are reclaimed after an idle period only when no active work or references remain.
- **Frontend-independent:** MiniApp is the first X5 client adapter; a future LVGL adapter can connect to the same Runtime without changing Core, HAIP, service APIs, or business packages.
- **Control/data separation:** bounded JSON messages carry control and metadata; file handles and chunked channels carry bulk data.
- **Portable Core:** C11, explicit allocator, bounded queues, optional platform services, no HyperFile dependency.

Embedded mode remains available for tests, development, and constrained targets; it is not the primary X5 deployment model.

## SDK Kits

The initial HyperApps SDK capability surface is defined in [SDK Kits Specification v0.1](docs/architecture/SDK-KITS-SPEC-v0.1.md): FileKit, NetKit, CryptoKit, and CredentialKit. Kits are frontend-independent and usable by Native HAR apps without HyperVM; Runtime services enforce app identity and permissions.

## Execution engine direction

HyperVM is planned as an optional WebAssembly execution subsystem. The initial engine is WAMR, with Wasm Core Modules implemented first and WebAssembly Component Model execution staged separately. HyperVM must remain decoupled from the Runtime Core and must use versioned, permission-checked Host APIs for system operations. See [HyperVM Wasm Architecture Specification v0.1](docs/architecture/HYPERVM-WASM-SPEC-v0.1.md).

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
- Optional Linux Process Supervisor with argv-only execution, bounded child slots, graceful-stop escalation, and explicit child reaping.
- Optional Linux `hyperapps-runtime` foreground Daemon bootstrap with a single-instance lock, private runtime directory, stale-socket handling, signal shutdown, and bounded HAIP connection loop.
- Connection manager tests cover peer identity resolution, handshake, request dispatch, and response framing.
- Listener tests cover occupied-path preservation, accept flags, peer credentials, normal cleanup, and replacement-path preservation.
- Fake-transport Client SDK unit tests plus Core lifecycle tests.
- GCC/Clang CI build and test workflow, including the minimal-feature configuration.
- Architecture Specification, Client SDK/HAIP boundary document, and HyperFile migration plan.

The installed-app credential registry, service-level authorization, client connect/reconnect lifecycle, request routing, task service, filesystem/network services, and frontend-specific adapters (MiniApp first; LVGL future) are **planned and not yet implemented**. The optional Linux Daemon is currently bootstrap/lifecycle groundwork, not a usable application IPC endpoint: it deliberately rejects all clients until trusted installed-app identity mapping and authorization are implemented. See the GitHub issues for executable milestones.

## Build

    cmake -S . -B build -DHA_BUILD_TESTS=ON
    cmake --build build
    ctest --test-dir build --output-on-failure

See [Architecture Specification](docs/architecture/SPEC-v0.1.md) and [HyperFile Native Migration Plan](docs/migration/HYPERFILE-NATIVE-MIGRATION.md).
