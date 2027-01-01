# SDK v0.15.3 MMI multiply/divide audit

## Implemented

- `PMULTW`: signed 32x32 parallel products for word lanes 0 and 2, updating both 64-bit HI/LO pipeline states and the 128-bit destination.
- `PMULTUW`: unsigned 32x32 parallel products for word lanes 0 and 2, updating both pipeline states and the destination.
- `PDIVW`: signed parallel word division for lanes 0 and 2, including divide-by-zero and `INT32_MIN / -1` cases. Quotients and remainders update the two HI/LO pipelines.
- `PDIVUW`: unsigned parallel word division for lanes 0 and 2, including divide-by-zero behavior.
- Added `tests/manual/mmi_muldiv_regression.cpp` to check decoder recognition and representative multiply/divide state transitions.

## Verification

- Fresh CMake configure and GCC 14.2 C++20 Release build with `-Werror`: PASS.
- Standalone regression executable linked against the freshly built EE and MIPS libraries: PASS.
- GoogleTest suite: NOT RUN (dependency unavailable offline).
- Android NDK/APK build: NOT VERIFIED.
- HMSTH retail ISO export, boot, rendering, audio and gameplay: NOT VERIFIED.

## Important remaining gaps

- `PMADDW`, `PMSUBW`, `PMADDUW`, `PMADDH`, `PMSUBH`, `PHMADH`, `PHMSBH`, `PMULTH`, `PDIVBW` and related accumulator semantics remain incomplete.
- The COP0 exception/privileged path and COP2/VU0 macro execution remain partial.
- These additions execute through the interpreter fallback; they are not native ARM64 emitter implementations.
