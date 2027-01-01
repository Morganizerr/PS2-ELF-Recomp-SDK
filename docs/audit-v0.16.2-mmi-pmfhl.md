# v0.16.2 MMI PMFHL / PMTHL integration audit

## Implemented

- `PMFHL` (`MMI funct=0x30`) recognizes modes 0..4: LW, UW, SLW, LH, and SH.
- `PMTHL.LW` (`MMI funct=0x31`, mode 0) writes the low 32-bit word of each of LO, HI, LO1, and HI1 while preserving the upper 32 bits.
- Unsupported PMFHL/PMTHL mode encodings remain unsupported rather than being silently accepted.
- Static C++ output uses `EeRuntime::StepInterpreter` for these operations, preserving runtime semantics.

## Validation scope

Regression tests cover decoding, PMFHL.LW pipeline lane ordering, PMTHL.LW accumulator writes, and static-lowering fallback selection. The implementation is not a claim of cycle accuracy or complete MMI coverage. Android NDK/APK validation remains a separate build step.
