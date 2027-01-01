# v0.15.8 handoff and verification boundary

## Included in this handoff

- SDK source tree and the currently staged upstream reference/adapter sources.
- GPL-3.0 license files and third-party notices.
- Linux GCC/Clang CI, GoogleTest CI, Android ARM64 APK CI, and tagged-release workflow.
- Android native CMake integration points and the Termux host-build helper.
- MMI and COP0 interpreter/recompiler changes documented in the preceding audit notes.

## Verified in the packaging environment

- Clean Linux Release CMake configure/build with GCC 14.2, C++20 and warnings-as-errors: PASS.
- `ps2sdk --version`, `ps2recomp --version`, and `ps2recomp --help`: PASS; version reports 0.15.8.
- The existing v0.15.7 test log records 81/81 tests passing. A fresh v0.15.8 test configure could not be repeated here because the local GoogleTest source cache was empty and network FetchContent timed out. The GitHub Tests workflow installs `libgtest-dev` and is the authoritative rerun.
- Android Gradle/NDK build was not run in this environment. The Android ARM64 workflow is included to build the APK on GitHub Actions.

## Compatibility boundary

This is **not** a claim of complete PS2 hardware emulation or universal retail-game compatibility. The implementation status table in `implementation-status.md` remains authoritative. In particular, full R5900 instruction semantics, COP0/TLB and interrupt behavior, COP2/VU macro and microprogram execution, IOP module ABI/services, CDVD runtime behavior, DMA/GIF/GS hardware timing, Vulkan GS rendering, and SPU2 output are not all complete or validated against retail HMSTH gameplay.

## First validation after pushing to GitHub

1. Confirm `Tests` and `Linux Build` workflows pass.
2. Confirm `Android ARM64 Build` produces `ps2sdk-android-arm64-debug-apk`.
3. Install the APK on the target device.
4. Import a legally owned ISO/BIN and save the complete Homebrew Lab report.
5. Export HMSTH and attach the export build log plus runtime report for the next bug-fix pass.
