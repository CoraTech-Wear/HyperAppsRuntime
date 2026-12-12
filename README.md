# HyperAppsRuntime

A lightweight, service-oriented application runtime built around a portable C11 Core. On Youdao X5, the target deployment is **Daemon-first**: MiniApps keep their existing UI and JavaScript host, while Runtime-managed native business services are installed, started on demand, and accessed through local IPC.

The Core does not require a JavaScript engine. MiniApp remains responsible for UI rendering, Vue/page lifecycle, navigation, and interaction logic. Runtime provides app registration, service discovery, native business execution, shared services, IPC, and resource management as these components are implemented.

## Architecture direction

- **Daemon-first on X5:** one HyperAppsRuntime manager process, with Unix Domain Socket IPC.
- **Hybrid isolation:** trusted lightweight system modules may be Daemon-resident; application business services default to separate managed processes.
- **Service-based sharing:** multiple authorized apps reuse a service instance rather than each loading a copy of its business native library.
- **On-demand lifecycle:** services start when requested and are reclaimed after an idle period only when no active work or references remain.
- **MiniApp stays the UI host:** a thin native IPC bridge connects it to Runtime; no second JS engine is required.
- **Control/data separation:** bounded JSON messages carry control and metadata; file handles and chunked channels carry bulk data.
- **Portable Core:** C11, explicit allocator, bounded queues, optional platform services, no HyperFile dependency.

Embedded mode remains available for tests, development, and constrained targets; it is not the primary X5 deployment model.

## Current implementation status

- C11 static Core library.
- Versioned status and lifecycle API.
- Pluggable allocator interface.
- Minimal lifecycle unit test.
- GCC/Clang CI build and test workflow.
- Architecture Specification updated for Daemon-first service management and migration plan.

The Daemon, HAIP transport, app/package manager, service manager, process supervisor, task service, filesystem/network services, MiniApp IPC bridge, and module loading are **planned and not yet implemented**. See the GitHub issues for executable milestones.

## Build

    cmake -S . -B build -DHA_BUILD_TESTS=ON
    cmake --build build
    ctest --test-dir build --output-on-failure

See [Architecture Specification](docs/architecture/SPEC-v0.1.md) and [HyperFile Native Migration Plan](docs/migration/HYPERFILE-NATIVE-MIGRATION.md).
