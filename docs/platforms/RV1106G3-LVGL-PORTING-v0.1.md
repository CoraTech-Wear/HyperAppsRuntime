# RV1106G3 LVGL Platform Bring-up Profile

**Version:** 0.1  
**Status:** Initial porting plan; hardware validation pending  
**Target:** Youdao listening device, Rockchip RV1106G3  
**OS:** Buildroot, Linux 5.x, uClibc  
**Display:** 480 x 640 (reported; verify from the panel/driver)

## 1. Goal

Bring up HyperApps as a native LVGL frontend on the RV1106G3 device. The vendor MiniApp environment is not the target frontend for this profile. It may remain installed for device-specific compatibility, but HyperApps must not depend on its JavaScript engine, APIs, package loader, or process model.

The frontend is independent of HyperAppsRuntime. It consumes the same versioned SDK/HAIP contracts as any other frontend. This keeps the application and service model reusable on CVI devices and future platforms.

## 2. Known facts and unknowns

### Confirmed by the device owner

- SoC: Rockchip RV1106G3.
- OS build system: Buildroot.
- Kernel: Linux 5.x (exact release/config not yet recorded).
- C library: uClibc (exact variant/version not yet recorded).
- Display resolution: believed to be 480 x 640; panel timing and rotation are not yet verified.
- Existing device UI: vendor MiniApp.

### Must be measured; do not infer

- Actual board RAM and available memory under the running firmware.
- CPU ABI: ARM EABI version, hard-float/soft-float, FPU/NEON compiler options.
- Dynamic loader path and exact uClibc build/version.
- Buildroot SDK/toolchain and sysroot.
- Display device/backend: DRM/KMS, fbdev, Wayland, or vendor-specific interface.
- Pixel format, stride, double-buffer/page-flip support, panel rotation.
- Touch/input event device, coordinate range, orientation and calibration.
- Backlight, suspend/resume and power-management interfaces.
- Available 2D acceleration (e.g. RGA) and the supported userspace API.
- Audio device and codec interfaces if the shell will expose audio controls.

Do not hard-code a presumed ABI, framebuffer path, input event number, pixel format, or memory size.

## 3. Target architecture

    HyperApps Shell (LVGL frontend)
      - desktop, navigation, settings, Apps Gallery
      - frontend state and presentation only
                 |
          HyperApps SDK / HAIP
                 |
           HyperAppsRuntime
      - app identity and permissions
      - lifecycle, service routing, IPC
      - FileKit / NetKit / CryptoKit / CredentialKit
                 |
       RV1106G3 Linux platform adapter
      - process, filesystem, sockets
      - display and input integration
      - platform crypto / TLS backends
                 |
       Buildroot + Linux 5.x + uClibc

LVGL is a frontend dependency, not a Runtime dependency. Runtime Core and Native HAR applications must remain buildable without LVGL.

## 4. Build profile

Use the vendor-provided Buildroot SDK whenever possible. Build all target binaries against the SDK sysroot and compiler. Host builds must never accidentally link host glibc libraries into target artifacts.

The first target profile should be explicit and reproducible:

- CMAKE_SYSTEM_NAME=Linux
- CMAKE_SYSTEM_PROCESSOR=arm
- C compiler and binutils from the device SDK
- CMAKE_SYSROOT set to the SDK sysroot
- compiler ABI flags copied from the SDK's generated toolchain configuration, not guessed
- target dependency prefixes restricted to the sysroot
- static/shared linkage chosen after inspecting the device loader and available libraries

Do not assume that an ARMv7 hard-float build for the CVI X5 is compatible with RV1106G3. The compiler triple, float ABI, libc and sysroot must match the RV1106G3 firmware.

## 5. LVGL integration decision

Do not select an LVGL display driver until the device nodes and vendor userspace stack have been inspected.

Candidate backends, in order of preference after validation:

1. DRM/KMS if the kernel exposes a usable DRM device and the SDK provides the matching userspace headers/libraries.
2. fbdev if the firmware exposes a functional /dev/fb* interface and the pixel format/stride are known.
3. Vendor display API if neither standard backend is usable or the vendor stack is required for panel/backlight integration.

Wayland is only a candidate if the firmware actually runs a compositor and exposes the relevant client libraries. Do not add a compositor solely for the first bring-up.

Input should be probed independently. Prefer the supported LVGL evdev integration only after confirming the touch device, event codes, coordinate range and rotation. Keep touch calibration/orientation in the platform configuration rather than app UI code.

RGA may be evaluated later for image conversion/scaling. It is not a general-purpose GPU and must not be treated as an LVGL GPU backend without a verified integration.

## 6. Memory and rendering policy

The board's usable RAM is not yet confirmed. The first bring-up must measure memory before setting LVGL draw-buffer sizes or Runtime budgets.

Initial constraints:

- Use a small, configurable draw buffer; avoid allocating a full-screen multi-buffer by default.
- Avoid full-resolution decoded image caches and unbounded font caches.
- Prefer compressed assets with bounded decode dimensions.
- Keep animations and shadows conservative on the first profile.
- Ensure UI rendering does not block Runtime IPC or process supervision.
- Record peak RSS for the shell, Runtime daemon and representative app workloads separately.
- Keep LVGL and Runtime allocation domains observable and independently configurable.

For a 480 x 640 screen, one full-screen 32-bit buffer is approximately 1.17 MiB before allocator overhead. This is a calculation, not a recommendation to allocate one or more full-screen buffers.

## 7. Bring-up milestones

### M0 — SDK and ABI identification

Capture the Buildroot SDK path/version, compiler triple, -dumpmachine, -print-sysroot, -print-multi-lib, dynamic loader, uClibc version, and the ELF attributes of a known vendor executable.

**Exit:** a reproducible toolchain file/preset can be written without guessing ABI flags.

### M1 — Display and input probe

Record display nodes, DRM resources or fbdev geometry, pixel format, stride, input event devices and touch coordinate ranges.

**Exit:** a minimal native test can clear the panel and receive touch events without relying on the vendor MiniApp runtime.

### M2 — LVGL smoke test

Build a minimal LVGL application against the selected backend and SDK. Show a static screen, handle touch, and report memory use.

**Exit:** stable display refresh and touch input across repeated launches and suspend/resume tests.

### M3 — HyperApps Shell skeleton

Add a small LVGL frontend target with navigation and placeholder screens. It must not implement app security or duplicate Runtime service logic.

**Exit:** shell starts independently and can connect to a mock SDK/HAIP service.

### M4 — Runtime integration

Connect the frontend to the Runtime client and add status/error/loading states for service calls. Keep the daemon fail-closed until the authentication and authorization work described in the Runtime security specs is complete.

**Exit:** authenticated session and permission-denied behavior tested; no app-supplied identity is trusted.

### M5 — HAR lifecycle and Apps Gallery

Integrate installation/update/uninstall UI only after the installer and protected app registry contracts are implemented.

**Exit:** package verification, install transaction, rollback and lifecycle behavior tested on target.

## 8. Device inventory commands

Run these read-only commands on the device and preserve the output with the firmware/SDK version:

    uname -a
    cat /proc/cpuinfo
    cat /proc/meminfo
    cat /etc/os-release 2>/dev/null
    cat /proc/version
    ls -l /lib/ld* /lib/libc* 2>/dev/null
    ls -l /dev/fb* /dev/dri/* /dev/input/* 2>/dev/null
    cat /proc/fb 2>/dev/null
    mount

If available in the SDK/toolchain:

    ${CROSS_COMPILE}gcc -dumpmachine
    ${CROSS_COMPILE}gcc -print-sysroot
    readelf -hW /bin/busybox
    readelf -AW /bin/busybox

Do not assume readelf, strings, find, or GNU coreutils exist on the target; run richer ELF inspection on the host SDK where possible.

## 9. Non-goals for this milestone

- Replacing the vendor firmware or boot chain.
- Reusing the vendor MiniApp runtime as a hidden dependency.
- Porting all Native HAR applications.
- Enabling the Runtime daemon's unimplemented Broker/installer authentication path.
- Adding a compositor or GPU stack before identifying the existing display path.
- Claiming target compatibility before a real SDK build and on-device smoke test.

## 10. Acceptance criteria

- RV1106G3 has a separate, documented platform profile.
- Toolchain ABI is taken from the actual Buildroot SDK.
- LVGL is isolated in the frontend target and does not leak into Runtime Core.
- Display and input backend choices are evidence-based.
- Memory budgets are measured on the actual firmware.
- Host CI and target validation are reported separately.
