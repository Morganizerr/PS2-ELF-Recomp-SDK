# Release notes — v0.19.2

## Direct disc boot-image loading

- Added reusable `cdvd::LoadBootElfFromDisc` helper to resolve `SYSTEM.CNF` -> `BOOT2`, extract the BOOT ELF, analyze it and load PT_LOAD/BSS into EE memory.
- Generated Android native-port template now supports direct ISO/raw BIN selection in addition to standalone BOOT ELF selection.
- Status UI reports disc parse state, resolved BOOT2 path and loaded entry point.
- Added a regression test for synthetic ISO -> SYSTEM.CNF -> BOOT2 -> ELF memory load.
- Updated SDK version metadata and porting status to distinguish the one-shot entry smoke path from a persistent gameplay runtime.

## HMSTH baseline

- Generated functions: 4,089
- Translated instructions: 363,095
- Unsupported occurrences: 4,905
- Statically reachable unsupported occurrences: 2,199
- Export readiness: false

The disc-loader integration does not reduce instruction coverage.

## Validation scope

- CMake Release build, GCC 14.2, C++20 and warnings-as-errors: passed.
- CLI version and HMSTH BIN recompilation: passed.
- Actual supplied HMSTH raw BIN -> SYSTEM.CNF -> BOOT2 extraction -> ELF PT_LOAD load smoke test: passed; BOOT2 `SLUS_202.51`, 1,472,560 bytes, entry `0x00100008`.
- Generated HMSTH C++ Clang C++20 syntax check: passed.
- Generated Android JNI native source Clang syntax check with JDK JNI headers: passed.
- Android template archive integrity: passed.
- Full GoogleTest suite and Android NDK/APK/device build: not run.
- No retail HMSTH gameplay, complete EE/IOP runtime, GS rendering or audio is claimed.
