# v0.18.6 — Add COP2 scalar transfers and MADD/MADDU coverage

## Changes

- Added EE COP2 scalar `MFC2` and `MTC2` decoding (`rs=0` and `rs=4`).
- Added lane-selecting runtime transfers between GPR low words and VU0 vector registers.
- Added R5900 `MADD` and `MADDU` decoding (MMI primary opcode, funct 0/1).
- Added HI/LO accumulation semantics and `rd` low-word result writeback for MADD/MADDU.
- Added native recompiler emission and interpreter paths for these instructions.
- Added regression tests for decoder recognition, COP2 lane transfers, MADD arithmetic, and generated helper emission.

## HMSTH recompilation (BIN input)

- Generated functions: 4,089 (unchanged)
- Translated instructions: 363,094 (previously 363,064)
- Unsupported instructions: 4,906 (previously 4,936; reduced by 30)
- Unsupported statically reachable from function entry: 2,200 (previously 2,215; reduced by 15)
- Unsupported not statically reachable: 2,706
- Suspected embedded-data heuristic count: 2,034 (diagnostic only; not silently excluded)
- Export readiness: false

The remaining unsupported report includes many reserved/unknown encodings and likely embedded data. They are not converted to NOPs or suppressed. The data heuristic is advisory only.

## Verification scope

- Clean CMake Release configure: passed.
- Core libraries and `ps2recomp` CLI built with GCC 14.2.0 and warnings-as-errors: passed.
- Focused standalone COP2/MADD/MADDU smoke test: passed.
- HMSTH BIN recompile: passed.
- Full GoogleTest configuration did not complete because dependency retrieval timed out; the committed GoogleTest file was not executed in this environment.
- No Android APK or playable gameplay validation is claimed.
