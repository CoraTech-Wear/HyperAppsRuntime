# E7Pro uClibc CI

The `E7Pro uClibc Target Build` workflow builds with the exact vendor SDK
provided at runtime. It does not use the generic Ubuntu ARM toolchain.

## Required GitHub Actions secrets

- `E7PRO_SDK_URL`: pinned HTTPS URL for the E7Pro/Buildroot SDK archive.
- `E7PRO_SDK_SHA256`: lowercase SHA256 of that exact archive.

Configure both repository secrets before running the workflow.

## Workflow behavior

The workflow:

1. Downloads and checksum-verifies the vendor SDK archive.
2. Requires a uClibc compiler executable in the archive.
3. Requires a sysroot containing `usr/include/stdio.h`.
4. Builds the Daemon and Native SDK example with the vendor toolchain.
5. Audits ELF32, ARMv7, hard-float ABI and uClibc interpreter dependencies.
6. Uploads a commit-bound deployment artifact.

The workflow intentionally remains `NOT DEVICE VERIFIED`. Its success proves
vendor-SDK ELF/build compatibility only; real startup and Native HAR behavior
still require E7Pro ADB verification.
