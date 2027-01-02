# PS2-ELF-Recomp-SDK v0.19.11

## Persistent EE interpreter slices

- Added `ps2sdk/ee/ee_scheduler.hpp` and `runtime/ee/src/ee_scheduler.cpp`.
- `EeScheduler` preserves the EE PC and pending branch-delay state across bounded execution slices.
- Supports a sentinel return PC, reports unsupported-instruction stops, and tracks executed instruction count.
- Samples acceptable EE interrupts at instruction boundaries, avoiding acceptance while executing a branch delay slot.
- Added a regression test covering multi-slice execution, branch delay-slot execution, and sentinel return.

## Verification

- Host CMake configure: PASS (`PS2SDK_BUILD_TESTS=OFF`, warnings-as-errors enabled).
- Host build of SDK libraries and both CLI targets: PASS.
- Standalone scheduler regression executable: PASS (branch, delay slot, sliced resume, sentinel).
- GoogleTest suite: NOT RUN in this environment; GoogleTest is not available locally and fetching dependencies is not assumed.
- Android NDK/Gradle APK build: NOT RUN.

## Compatibility boundary

This scheduler is a persistent, budgeted EE interpreter execution-loop foundation. It is not a cycle-accurate EE scheduler and does not implement IOP scheduling, DMAC timing, VIF/GIF/GS synchronization, VU microprogram scheduling, or SPU2 timing. It does not make the HMSTH retail game playable by itself.
