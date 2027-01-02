# Audit v0.17.4 — HMSTH R5900 condition codes and traps

Date: 2027-01-02

## Changes
- Added SPECIAL funct 0x01 MOVCI decode and lowering.
- Added all eight FCC condition-code bits to EE runtime state.
- Added FCSR FCC0/FCC1..FCC7 synchronization.
- Updated BC1 branch and COP1 compare lowering to carry condition-code indices.
- Added TGE/TGEU/TLT/TLTU/TEQ/TNE register trap decode and lowering.
- Added Trap exception code (MIPS ExcCode 13).
- EE snapshots now use version 2 and still accept version 1 snapshots.

## HMSTH BIN result
- Functions generated: 4,089
- Translated instructions: 362,863
- Unsupported instructions: 5,137 (down from 8,223 in v0.17.3)
- Statically reachable unsupported: 2,373
- Not statically reachable unsupported: 2,764
- Suspected embedded-data heuristic candidates: 521
- Export readiness: NOT READY

## Validation
- Host Release CMake build: passed with warnings-as-errors.
- Focused MOVCI / trap / snapshot runtime harness: passed.
- Generated HMSTH C++ syntax-only compile: passed.
- Full GoogleTest suite: not run; dependency acquisition timed out in this environment.
- Android APK and gameplay: not tested.

The 5,137 remaining unsupported instructions are not silently discarded. The strict readiness gate remains false.
