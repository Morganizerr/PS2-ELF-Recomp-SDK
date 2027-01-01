# v0.14.0 Engineering Audit

## Scope
This update is a focused correctness patch based on inspection of the v0.13.0 source archive and its reported reachability counters. It does not attempt to hide or suppress unsupported instructions.

## Source findings and changes

1. **Pseudo-direct J/JAL target calculation:** the reachability analyzer used the high 4 bits from `PC`, but MIPS pseudo-direct jump targets use the high region from `PC + 4`. This is observable at a 256 MiB boundary. The analyzer now uses `((pc + 4) & 0xF0000000) | index`.
2. **Signed branch displacement:** negative signed immediates were left-shifted. Left-shifting a negative signed integer is undefined behavior in C++. The decoder and reachability analyzer now multiply the sign-extended displacement by four in a wider signed type.
3. **ERET classification:** reachability previously classified every COP0 instruction whose low function field was `0x18` as ERET. It now requires the complete encoding `0x42000018`.
4. **Regression coverage:** tests were added for negative branch offsets, the J target region boundary, and ERET exact-encoding discrimination.

## Important limits retained

- `0 unreachable traps` is not proof that every code path has been discovered. Indirect calls/jumps, exception returns, jump tables, and function pointers still require more complete analysis.
- Prologue and direct-call seeds are heuristic entry candidates, not a proof of function boundaries.
- Unsupported instruction classification must not be “fixed” by replacing instructions with NOPs or assuming every unsupported word is executable code.
- VU0 macro decoding, VU1 microprogram execution, IOP/IRX runtime compatibility, GS rendering, SPU2 audio output, and game-specific boot dependencies remain separate workstreams.
- Generated C++ still uses `EeRuntime` semantic helpers; this is not yet a fully self-contained direct R5900-to-ARM64 backend.

## Verification

- CMake configure: PASS (host Linux, GCC 14.2.0, C++20).
- Release build with `-Wall -Wextra -Wpedantic -Werror`: PASS; `ps2recomp` and `ps2sdk` linked.
- GoogleTest: NOT RUN locally. GoogleTest was not installed, and the FetchContent configure attempt did not complete in the available environment. New test source is wired into the suite for CI.
- Android Gradle/NDK APK build: NOT RUN.
- Retail PS2 game boot/gameplay: NOT VERIFIED.
