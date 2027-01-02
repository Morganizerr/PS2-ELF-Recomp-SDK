# v0.18.5 — Correct EE global interrupt gating and exception entry state

## Changes

- Corrected EE interrupt eligibility to require both `Status.IE` (bit 0) and `Status.EIE` (bit 16), while still requiring a pending line enabled by `Status.IM` and excluding `EXL`/`ERL` states.
- Kept `EI`/`DI` mapped to the EE master-enable `EIE` bit; they do not implicitly set the independent `IE` bit.
- Corrected level-1 interrupt entry to set `Status.EXL` without shifting the low six Status bits. The EE Status layout uses IE/EXL/ERL/KSU in these positions; the previous shift incorrectly modified ERL/KSU.
- Updated interrupt regression tests and scheduler test setup to explicitly enable both global gates.

## Verification scope

- This release is a COP0 correctness fix. It does not add instruction translators or change the HMSTH recompilation coverage.
- Full GoogleTest results are reported separately; no gameplay or Android APK validation is implied.
