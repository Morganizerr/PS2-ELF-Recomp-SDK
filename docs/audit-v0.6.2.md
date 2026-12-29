# v0.6.2 Integration Audit

## Changes applied

- Added `ps2sdk_vu1` to the GoogleTest executable link dependencies so VU1 test references resolve when the test target is built.
- Set `DOWNLOAD_EXTRACT_TIMESTAMP TRUE` for the GoogleTest FetchContent archive.
- Bumped CMake and Android app versions to 0.6.2 (Android versionCode 10).
- Updated JNI version reporting to 0.6.2.
- Changed the no-GPU-probe fallback badge from a misleading “Vulkan Ready” label to “Vulkan probe unavailable”.
- Rewrote implementation status and README verification notes to distinguish a successful Linux build from unverified test, Android, GPU-rendering, and game-compatibility claims.

## Verification performed

- Linux Release configure/build: PASS using GCC 14.2.0, C++20, warnings-as-errors.
- `ps2recomp` and `ps2sdk` link: PASS; `ps2recomp --version` reports 0.6.2.
- Standalone DADDIU decoder/interpreter smoke test: PASS (sign-extended result verified).
- CLI benchmark command: PASS as a synthetic subsystem microbenchmark; it is not a game-performance benchmark.
- GoogleTest configure/run: NOT VERIFIED. The environment had no installed GoogleTest and FetchContent did not complete before timeout (offline/network restriction).
- Android APK: NOT VERIFIED; Android SDK/NDK/Gradle toolchain was not available in the audit environment.
- Vulkan GPU rendering: NOT IMPLEMENTED by the existing `GsVulkanBackend`; current path is software GS rendering/framebuffer staging.
- Real game execution: NOT VERIFIED.

## Known limitations retained

This patch does not claim to complete the PS2 hardware model. VU, IOP, DMA/SIF/VIF/GIF, GS, SPU2 and CDVD remain partial implementations. A successful host build is not evidence that a commercial game can boot or reach gameplay.
