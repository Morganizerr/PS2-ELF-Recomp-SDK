# Changelog

## v0.5.1 (2026-12-29)

### Fixed
- **Version drift**: Unified SDK version to `0.5.1` across `CMakeLists.txt`, CLI (`main.cpp`), `StaticRecompiler` generated header, `vk_probe.hpp`, Android Gradle (`versionCode = 7`), `native_bridge.cpp`, and `MainActivity.kt`.
- **Branch delay slot ordering bug** in `StaticRecompiler`: Conditional branches now capture `_br_take = (<cond>)` *before* executing the delay slot instruction.
- **Incomplete disassembler**: Added `sllv`, `srlv`, `srav`, `dsllv`, `dsrlv`, `dsrav`, `movz`, `movn`, `pcpyld`, `pcpyud`, `paddb`, `paddh`, `psubb`, `psubh`, `psubuw`, `pmaxw`, `pminw`, `mult1`/`div1`/`mfhi1`/`mflo1`, `lwu`, `lwl`/`lwr`, `swl`/`swr`, `lwc1`/`swc1`, `lqc2`/`sqc2`, `bc1f`/`bc1t`/`bc1fl`/`bc1tl`, `abs.s`/`neg.s`/`sqrt.s`/`cvt.*`/`c.*.s`.
- **Non-return `JR` and `JALR`** codegen now emits indirect dispatch (`ee.DispatchCall`) instead of trapping as `"Branch codegen pending"`.
- **CLI `benchmark`** now executes a real EE interpreter loop + VU0 + GS software sprite rasterization + `GsVulkanBackend` staging workload instead of hardcoded frame times.

### Added
- **Initial audit**: `docs/audit-v0.5.0.md`.
- **MIPS R5900 decoder**: `InstructionCategory` enum, primary opcode tracking, `REGIMM` (`BLTZL`/`BGEZL`/`BLTZAL`/`BGEZAL`/`BLTZALL`/`BGEZALL`), `COP2` recognition with explicit unsupported diagnostics, `MMI` pipeline 1 (`MULT1`/`MULTU1`/`DIV1`/`DIVU1`/`MFHI1`/`MFLO1`/`MTHI1`/`MTLO1`), and extended packed SIMD ops.
- **EE Runtime & Interpreter**: `ExecutionMode` (`NativeRecompiled`, `InterpreterFallback`, `Mixed`), `EeStats`, instruction tracing ring buffer, `COP0` register read/write, `ExceptionCode`/`RaiseException`, `HI1`/`LO1`, `FPU` accumulator & condition bit, and `RunInterpreter` loop with accurate delay slot & branch-likely semantics.
- **Differential testing**: Added `tests/unit/test_differential.cpp` comparing interpreter vs. native execution across arithmetic, logical, shifts, branches, delay slots, branch-likely nullification, memory, MMI, function calls, and subsystems.
- **PS2 Subsystems**:
  - `VectorUnit`: broadcast ops (`VAddBC`/`VSubBC`/`VMulBC`), `VMAdd`/`VMSub`, ACC/Q/P/I accessors, data/micro memory R/W.
  - `DmaController`: PS2 source-chain tag decoding and traversal (`REFE`, `CNT`, `NEXT`, `REF`, `REFS`, `CALL`, `RET`, `END`).
  - `SifInterface`: command handler registry and RPC/CMD telemetry counters.
  - `IopRuntime`: GPR/PC accessors, bounds-checked RAM R/W, module lookup.
  - `GifPacketDecoder`: `PACKED`, `A+D`, `REGLIST`, and `IMAGE` stream decoding.
  - `GsState`: RGBA32 framebuffer representation, point/sprite/triangle software rasterization, `TRXDIR` upload tracking.
  - `Spu2State`: 2 MB SPU2 RAM R/W, active voice count, stereo `MixSamples` interface.
  - `GsVulkanBackend`: Concrete `IVulkanBackend` implementation connected to `GsState` framebuffer staging.
- **`game.toml` profile system**: `runtime/common/include/ps2sdk/game_profile.hpp`, `sdk/profiles/game.toml`, and `ps2recomp init --format toml|json`.
- **CLI**: Added `ps2recomp` binary target alongside `ps2sdk` and `--report <file.json>` export for `recompile`.
- **CI**: Added Clang build + test job in `.github/workflows/linux-build.yml` and expanded CLI smoke tests.
- **Documentation**: Added `building.md`, `elf-format.md`, `recompiler.md`, `runtime.md`, `android.md`, `vulkan.md`, `compatibility.md`, `testing.md`, and `limitations.md`.
