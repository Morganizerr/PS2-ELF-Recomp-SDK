# SDK v0.15.2 MMI semantic integration audit

## Implemented in this increment

- Added EE interpreter semantics for PABSW, PABSH, PADSBH, PSLLVW, PSRLVW, PSRAVW, PLZCW, PEXEH, PREVH, PEXEW, PROT3W, PINTEH, PINTH, PEXT5, PPAC5, PMFHI, PMFLO, PMTHI, PMTLO, PEXCH and PEXCW.
- Added generated-code fallback calls to `EeRuntime::StepInterpreter` for these operations. This is a correctness fallback, not native lowering.
- Added GoogleTest regression source for representative arithmetic, packing, and emitter behavior.

## Verification

- GCC 14.2 C++20 Release build with `-Werror`: PASS.
- Standalone EE runtime MMI regression harness (PABSW, PADSBH, PEXT5/PPAC5 and decoder check): PASS.
- Full GoogleTest suite: NOT RUN (GoogleTest dependency unavailable in the offline build environment).
- Android APK/NDK build: NOT VERIFIED.
- HMSTH retail-game export, boot and gameplay: NOT VERIFIED.

## Remaining gaps

- MMI multiply/accumulate, division, and full MMI HI/LO semantics still need implementation and differential tests.
- COP0 privileged/system operations and COP2/VU0 macro coverage remain partial.
- Many decoder-recognized instructions still need direct native emitter support or a verified interpreter fallback.
- Upstream PS2Recomp/PCSX2/ARMSX2 modules remain vendored where documented; this increment does not claim that all upstream modules are integrated into the active build graph.
