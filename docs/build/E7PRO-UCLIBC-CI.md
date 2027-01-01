# E7Pro uClibc CI

The `E7Pro uClibc Target Build` workflow uses the same pinned Bootlin
uClibc-ng toolchain as `CoraTech-Wear/hyperfile-e7pro`. It does not use the
generic Ubuntu ARM toolchain or require vendor SDK secrets.

Toolchain:

```text
armv7-eabihf--uclibc--stable-2024.05-1
```

## Workflow behavior

The workflow:

1. Downloads and checksum-verifies the pinned Bootlin archive.
2. Extracts and discovers the uClibc-ng compiler.
3. Builds the Daemon and Native SDK example with that toolchain.
4. Audits ELF32, ARMv7, hard-float ABI and uClibc interpreter dependencies.
5. Uploads a commit-bound deployment artifact.

The workflow intentionally remains `NOT DEVICE VERIFIED`. Its success proves
uClibc-ng ELF/build compatibility only; real startup and Native HAR behavior
still require E7Pro ADB verification.
