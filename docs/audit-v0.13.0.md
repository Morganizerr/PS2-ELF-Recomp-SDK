# v0.13.0 Engineering Audit

## Scope

This release improves the non-destructive CFG reachability report. It does not claim to complete the R5900 instruction set, resolve arbitrary indirect control flow, or make HMSTH playable.

## Changes

- `ReachabilityResult` now records the number of marked delay slots, unresolved indirect JALR calls, unresolved indirect JR/ERET transfers, and control-flow targets that do not map to an executable instruction.
- JALR is treated as an indirect call: its dynamic callee remains unresolved, while the statically known return continuation at `PC+8` is explored.
- JR through a register other than `$ra` is reported as an unresolved indirect jump. Conventional `jr $ra` remains a return.
- ERET is reported as an unresolved dynamic transfer.
- The Android unsupported-instruction report prints these counters alongside reachable and unreachable traps.
- Added regression tests for JALR, delay slots, and indirect JR.

## Interpretation of the HMSTH v0.12.0 report

The supplied report had 359,394 translated instructions and 8,606 unsupported markers. Its CFG reported 257,577 reachable instruction addresses and zero reachable traps, while all 8,606 markers were unreachable under the then-current seed and flow model. This is not proof that those markers are harmless: indirect function pointers, jump tables, missing entry seeds, exception returns, dynamically loaded code, and incorrect code/data boundaries can hide executable paths.

The heuristic estimate of 3,003 likely-code markers and 5,603 likely-data markers is advisory only. No marker is converted to NOP and no embedded data is removed by this release.

## Verification limits

- Reachability is conservative but incomplete; dynamic JR/JALR targets are not resolved without data-flow or runtime evidence.
- This change does not implement missing SPECIAL/MMI/COP0/COP2 instruction semantics.
- It does not add direct ARM64 instruction lowering.
- It does not complete IOP/IRX services, VU microprogram execution, GS rendering, SPU2 Android output, or game-specific asset loading.
- Android APK build and retail HMSTH gameplay require separate CI/device validation.
