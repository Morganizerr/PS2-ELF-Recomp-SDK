# v0.15.6 MMI semantic integration audit

## Implemented in EE interpreter

- `PMADDW` and `PMSUBW`: two active word pipelines, 64-bit HI/LO accumulator state, and destination register writeback. `PMADDW` includes the PCSX2-modeled R5900 correction behavior.
- `PMADDH` and `PMSUBH`: eight signed halfword products accumulated into the corresponding 32-bit HI/LO lanes.
- `PMULTH`: eight signed halfword products replace the corresponding HI/LO lanes.
- `PHMADH`: pairwise halfword multiply-add results and the second product lane are retained in HI/LO.
- `PHMSBH`: pairwise difference and complemented odd-product lane behavior are retained in HI/LO.
- `PDIVBW`: four signed word lanes divided by the signed low halfword divisor, including divide-by-zero and signed overflow handling.

## Validation performed

- GCC 14.2 Release host build with C++20 and `-Werror`.
- Standalone regression program decodes and executes PMADDW, PMSUBW, PMADDH, PHMADH, PMULTH, PMSUBH, PHMSBH, and PDIVBW.
- Regression checks include output GPR lane ordering and representative HI/LO pipeline values.

## Important caveats

- The implementation is interpreter-side; the static C++ emitter currently routes unsupported native lowering through the runtime interpreter fallback where that path is configured.
- This audit does not establish complete cycle accuracy or all hardware edge cases.
- Full GoogleTest execution was not available in the environment because the SDK's expected `GTest::gtest_main` dependency target could not be resolved from the bundled PCSX2 test copy.
- COP0 privileged/TLB behavior, full VU0/VU1 microprogram execution, and graphics/audio subsystem compatibility remain separate incomplete work.
