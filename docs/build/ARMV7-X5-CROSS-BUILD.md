# ARMv7 / X5 cross-build

## Target ABI

The X5 target profile for this project is:

- Linux on 32-bit ARMv7 (ELF32, little-endian).
- ARM EABI5 with the hard-float calling convention.
- VFPv3-D16 compile target.
- glibc 2.23 userspace.
- Dynamic loader: `/lib/ld-linux-armhf.so.3`.

The toolchain file `cmake/toolchains/armv7-linux-gnueabihf.cmake` selects
`arm-linux-gnueabihf-gcc` by default and applies
`-march=armv7-a -mfloat-abi=hard -mfpu=vfpv3-d16`.

Override the compiler with `HA_ARM_CC` and provide the actual X5/Buildroot
sysroot with `HA_ARM_SYSROOT`. The sysroot must contain the target headers,
startup objects, libc, and linker scripts from the X5-compatible toolchain.
Do not use a random ARM sysroot as a substitute for the device's glibc 2.23
environment.

## Build Core and Daemon separately

Core-only build (no Unix socket, JS engine, tests, or unrelated services):

```sh
HA_ARM_SYSROOT=/path/to/x5/sysroot \
cmake -S . -B build-x5-core \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/armv7-linux-gnueabihf.cmake \
  -DHA_BUILD_TESTS=OFF -DHA_BUILD_SHARED=OFF
cmake --build build-x5-core --parallel
```

Daemon build (Linux UDS enabled, JS engine still disabled):

```sh
HA_ARM_SYSROOT=/path/to/x5/sysroot \
cmake -S . -B build-x5-daemon \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/armv7-linux-gnueabihf.cmake \
  -DHA_BUILD_TESTS=OFF -DHA_BUILD_SHARED=OFF \
  -DHA_ENABLE_UNIX_SOCKET=ON -DHA_BUILD_DAEMON=ON
cmake --build build-x5-daemon --parallel
```

Inspect the Daemon executable:

```sh
arm-linux-gnueabihf-readelf -h build-x5-daemon/hyperapps-runtime
arm-linux-gnueabihf-readelf -A build-x5-daemon/hyperapps-runtime
arm-linux-gnueabihf-readelf -l build-x5-daemon/hyperapps-runtime
scripts/verify-armv7-elf.sh build-x5-daemon/hyperapps-runtime
```

The verifier checks ELF32, little-endian ARM, ARMv7 attributes, hard-float
argument passing, and (for dynamically linked executables) the expected
`ld-linux-armhf.so.3` interpreter.

## CI versus X5 compatibility

The GitHub Actions cross-build uses Debian's packaged
`arm-linux-gnueabihf` compiler/sysroot. It validates the architecture,
calling convention, and that Core/Daemon compile and link. Its sysroot may
have a newer glibc than X5, so this CI result is **not** a glibc 2.23
compatibility claim.

The X5 compatibility gate requires rebuilding with the actual Buildroot
sysroot/toolchain and inspecting undefined GLIBC symbol versions. Final
acceptance also requires running the Daemon on the device. No cross-build
artifacts are committed to the repository.
