# Testing

## Suites (`tests/unit/`)
1. `test_elf_parser.cpp`: Synthetic PS2 ELF32 parsing, symbols, relocations, branch target discovery, malformed ELF rejection, binary classifier, structured JSON logger.
2. `test_recomp_pipeline.cpp`: R5900 decoder & disassembler (including real crt0 patterns), static recompiler output, EE runtime memory/GPR/HI-LO/MMI/COP1/syscalls, CDVD `SYSTEM.CNF`, hardware subsystem smoke tests.
3. `test_differential.cpp`: Differential comparison between `EeRuntime::RunInterpreter` and native execution covering arithmetic, logical, shifts, `MULT`/`DIV`, branch delay slot ordering (delay slot modifying condition register), branch-likely nullification, memory, MMI, function calls, DMA chain transfers, GIF `A+D` -> GS -> `GsVulkanBackend` staging, IOP, SPU2, `game.toml` round-trip, and COP2 unsupported diagnostics.

## Verified Sandbox Result (v0.5.1)
Compiled with `g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`: **19/19 tests passed, 0 assertion failures**.
