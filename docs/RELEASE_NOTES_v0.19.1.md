# Release notes — v0.19.1

## Runtime integration improvements

- Generated guest function table is now connected to `EeRuntime::RegisterFunction` through `RegisterGeneratedFunctions`.
- Android project export recognizes current generated guest function signatures and emits a separate dispatch registry translation unit.
- Generated native-port template initializes runtime dispatch and includes a BOOT ELF picker/loader plus a one-shot entry-point dispatch smoke action.
- New `LoadElfImage` helper validates PT_LOAD ranges, copies initialized segment bytes, zeroes BSS, and validates that the entry point is inside an executable segment.

## HMSTH analysis

- Generated functions: 4,089
- Dispatch registrations: 4,089
- Translated instructions: 363,095
- Unsupported occurrences: 4,905
- Reachable unsupported occurrences: 2,199
- Export readiness: false

## Validation and limitations

- Host CMake Release build with warnings-as-errors: passed.
- Generated HMSTH source Clang C++20 syntax check: passed.
- Generated registry syntax check: passed.
- Android template synchronization and host build/dispatch/ELF-loader smoke test: passed.
- Kotlin export-regex regression: passed.
- Full GoogleTest suite and Android NDK/APK build were not run in this environment.
- No actual HMSTH gameplay is claimed. Direct BIN/CUE boot, full IOP/IRX, DMA/VIF/GIF/GS, VU microprograms, SPU2 audio, and persistent game loop remain incomplete.
