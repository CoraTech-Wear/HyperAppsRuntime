# HyperAppsRuntime

A lightweight, cross-platform native runtime built around a C11 Core. The Core does not require a JavaScript engine. Embedded hosts such as Youdao MiniApp can retain ownership of their UI and JS context while calling Runtime services through a native bridge.

## Current status

- C11 static Core library.
- Versioned status and lifecycle API.
- Pluggable allocator interface.
- Minimal lifecycle unit test.
- GCC/Clang CI build and test workflow.

Filesystem, network, scheduler, IPC, daemon, native module loading, and JS engine adapters are not implemented yet.

## Build

    cmake -S . -B build -DHA_BUILD_TESTS=ON
    cmake --build build
    ctest --test-dir build --output-on-failure

See docs/architecture/SPEC-v0.1.md.
