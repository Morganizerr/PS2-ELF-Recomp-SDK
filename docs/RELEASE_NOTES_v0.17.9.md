# PS2-ELF-Recomp-SDK v0.17.9

## Included changes
- Adds standalone DMAC global register state for D_CTRL, D_STAT and D_PCR in `runtime/dma/include/ps2sdk/dma/dma_controller.hpp`.
- Models D_STAT channel completion status bits (0-9), write-one-to-clear status, and write-one-to-toggle channel masks (16-25).
- Adds an interrupt-line callback based on pending enabled channel status or bus-error status.
- Adds GoogleTest regression source `tests/unit/test_v0179_dma_controller.cpp`.
- Updates CMake, CLI and Android app version metadata to 0.17.9.

## Important integration boundary
This release does **not** connect the DMAC component to EE MMIO address decoding, the EE interrupt controller, or the COP0 branch-condition signal. D_CTRL/D_STAT/D_PCR are currently exposed through the standalone DmaController API. Channel arbitration, device-specific transfer semantics and complete PS2 DMAC behavior remain incomplete.

## Validation performed
- Clean host CMake Release configure with tests disabled: passed.
- Host Release build of SDK core and both CLI executables with warnings-as-errors: passed.
- Standalone C++20 DMAC smoke test covering normal transfer status, mask toggle, interrupt transitions, D_CTRL and D_PCR: passed.
- CLI version: `ps2recomp 0.17.9`.
- HMSTH BIN recompile: completed, 4,089 functions, 363,064 translated instructions, 4,936 unsupported instructions (2,215 statically reachable).
- Full GoogleTest suite was not run: the available local GoogleTest FetchContent source was incomplete and network fetch timed out. The new GoogleTest regression source is included but is not claimed as executed.
