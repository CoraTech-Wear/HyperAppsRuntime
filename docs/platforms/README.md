# Platform Bring-up

HyperApps keeps frontend and platform adapters separate from Runtime Core.

| Platform | Target | Frontend | Status |
|---|---|---|---|
| CVI | CV1826 / Youdao X5 | Existing MiniApp frontend | Existing integration; ABI-specific |
| Rockchip | RV1106G3 / Youdao listening device | LVGL | Bring-up profile defined; target validation pending |

Platform-specific binaries must be built with the matching vendor SDK/sysroot. Similar CPU architecture labels do not imply ABI or libc compatibility.

## Profiles

- [RV1106G3 LVGL Bring-up Profile](RV1106G3-LVGL-PORTING-v0.1.md)
