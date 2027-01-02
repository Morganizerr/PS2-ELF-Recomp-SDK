# HMSTH recompilation audit — SDK v0.19.9

## Update from v0.19.8
- Implemented R5900 SPECIAL funct 0x1C–0x1F: DMULT, DMULTU, DDIV and DDIVU.
- Added EE runtime operations, interpreter dispatch and static C++ code generation.
- Added regression coverage for decoding, unsigned 64x64 multiplication and signed 64-bit division.
- Host build with `-Wall -Wextra -Wpedantic -Werror` passed.
- HMSTH unsupported occurrences decreased from 4,905 to 4,481 (424 fewer).
- Statically reachable unsupported occurrences decreased from 2,199 to 2,037 (162 fewer).

## Current measurement
- Generated functions: 4,089
- Translated instructions: 363,519
- Unsupported occurrences: 4,481
- Statically reachable unsupported occurrences: 2,037
- Suspected embedded-data heuristic candidates: 2,874
- Export readiness: false

The reduction is from implemented instruction semantics, not from suppressing or reclassifying trap records. Remaining candidates require further decoder, code/data, and CFG analysis. Android NDK build and actual HMSTH gameplay remain unverified.
