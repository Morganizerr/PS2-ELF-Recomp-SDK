# Codebase Audit: PS2-ELF-Recomp-SDK v0.5.0

Audit conducted prior to upgrading to **v0.5.1**.

## 1. Repository Inventory

- **Build System**: Root `CMakeLists.txt`, `CMakePresets.json`, per-module CMake files (`compiler/{elf,mips,analysis,recompiler,cli}`, `runtime/ee`, `tests`, `android/native`).
- **Compiler Modules**: `elf` (`elf32_types.hpp`, `elf_analyzer.{hpp,cpp}`, `iso_extractor.hpp`), `mips` (`r5900_types.hpp`, `r5900_decoder.{hpp,cpp}`), `analysis` (`cfg.{hpp,cpp}`), `recompiler` (`recompiler.{hpp,cpp}`), `cli` (`main.cpp`).
- **Runtime Modules**: `common`, `ee`, `vu0`, `dma`, `sif`, `iop`, `gif`, `gs`, `spu2`, `cdvd`.
- **Graphics & Profiling**: `graphics/vulkan/{vk_backend.hpp, vk_probe.hpp}`, `tools/profiler/perf_metrics.hpp`.
- **Android**: Kotlin `MainActivity.kt`, JNI `native_bridge.cpp`, Gradle Kotlin DSL (`build.gradle.kts`), `AndroidManifest.xml`, launcher icons.
- **CI Workflows**: `linux-build.yml`, `android-build.yml`, `tests.yml`, `release.yml`.
- **Tests**: `tests/unit/test_elf_parser.cpp`, `tests/unit/test_recomp_pipeline.cpp`, `synthetic_elf_builder.hpp`.

## 2. Version Drift Identified

| File | Reported Version in v0.5.0 | Status |
| --- | --- | --- |
| `CMakeLists.txt` | `0.2.0` | Stale |
| `compiler/cli/src/main.cpp` | `0.2.0` | Stale |
| `graphics/vulkan/include/ps2sdk/vulkan/vk_probe.hpp` | `0.3.0` (`VK_MAKE_VERSION(0,3,0)`) | Stale |
| `compiler/recompiler/src/recompiler.cpp` | `0.4.0` (header banner) | Stale (visible in Android UI screenshot) |
| `android/app/build.gradle.kts` | `0.5.0` | Current |
| `android/native/native_bridge.cpp` | `0.5.0` | Current |
| `android/app/src/main/kotlin/com/ps2recomp/sdk/MainActivity.kt` | `0.5.0` | Current |

## 3. Search Findings (`TODO`, `FIXME`, `stub`, `placeholder`, `HandleUnsupported`, `StepInterpreter`)

- Zero literal `TODO` / `FIXME` comments in source files.
- `HandleUnsupported` is declared in `ee_runtime.hpp`, implemented in `ee_runtime.cpp` (increments `unsupported_traps_` and logs/invokes callback), and emitted in `recompiler.cpp` lines 134 and 202.
- `StepInterpreter` is declared in `ee_runtime.hpp`, implemented in `ee_runtime.cpp`, and called by `recompiler.cpp` for `MULT`, `MULTU`, `DIV`, `DIVU`, `MTC1`, `MFC1`, as well as `native_bridge.cpp` line 268.
- No silent `NOP` fallback was found in `recompiler.cpp` for unsupported opcodes; unsupported opcodes correctly emit `ee.HandleUnsupported(pc, raw)`.

## 4. Concrete Bugs & Gaps Found

### 4.1 Static Recompiler (`compiler/recompiler/src/recompiler.cpp`)
1. **Branch Delay Slot Evaluation Bug**: For conditional branches (`BEQ`, `BNE`, `BLEZ`, `BGTZ`, `BLTZ`, `BGEZ`), v0.5.0 emitted the delay slot statement *before* evaluating `BranchCondition(d)`. If the delay slot writes `rs` or `rt`, the branch compares the wrong (post-delay-slot) value.
2. **Missing Non-Return `JR` and `JALR`**: `JR $t0` (`rs != 31`) and `JALR` hit `"Branch codegen pending"` and trapped to `HandleUnsupported`.
3. **Missing Translations for Decoded Instructions**: `Sllv`, `Srlv`, `Srav`, `Movz`, `Movn`, `Break`, `Mfc0`, `Mtc0`, `Eret`, `Pcpyld`, `Pcpyud`, `AddaS` were decoded in `r5900_decoder.cpp` but lacked cases in `StaticRecompiler::TranslateInstruction`.
4. **Thin Unsupported Diagnostics**: `UnsupportedInstructionRecord` stored only `{pc, raw, reason}` without decoded opcode name or instruction category.

### 4.2 MIPS R5900 Decoder (`compiler/mips/src/r5900_decoder.cpp`)
1. **Incomplete Disassembler**: `Sllv`, `Srlv`, `Srav`, `Movz`, `Movn`, `Pcpyld`, `Pcpyud` fell through to `.word` in `Disassemble()`.
2. **Missing Instruction Groups**:
   - `REGIMM`: `BLTZL`, `BGEZL`, `BLTZAL`, `BGEZAL`, `BLTZALL`, `BGEZALL`
   - `SPECIAL`: `DSLLV`, `DSRLV`, `DSRAV`
   - `I-Type`: `LWU`, `LWL`, `LWR`, `SWL`, `SWR`, `LWC1`, `SWC1`
   - `COP1`: `ABS.S`, `NEG.S`, `SQRT.S`, `CVT.S.W`, `CVT.W.S`, `C.EQ.S`, `C.LT.S`, `C.LE.S`, `BC1F`, `BC1T`, `BC1FL`, `BC1TL`
   - `COP2` (`0x12`): Completely absent (no `LQC2`/`SQC2`/`QMFC2`/`QMTC2`/VU0 macro op recognition).
   - `MMI`: `MULT1`, `MULTU1`, `DIV1`, `DIVU1`, `MFHI1`, `MFLO1`, `MTHI1`, `MTLO1`, `PADDB`, `PADDH`, `PSUBUW`, `PSUBB`, `PSUBH`, `PMAXW`, `PMINW`.

### 4.3 EE Runtime & Interpreter (`runtime/ee/`)
1. `StepInterpreter` did not handle **any** branch or jump instruction (`BEQ`, `BNE`, `J`, `JAL`, `JR`, `JALR`, etc.).
2. `StepInterpreter` had no execution loop (`RunInterpreter`), no execution mode enum (`NativeRecompiled`, `InterpreterFallback`, `Mixed`), no instruction trace buffer, no fallback/native/branch/exception counters, and no `COP0` register read/write or exception handling.
3. No second HI1/LO1 pipeline registers (needed for R5900 `MULT1`/`DIV1`/`MFHI1`/`MFLO1`).

### 4.4 Hardware Subsystems (`runtime/`)
- `dma`, `sif`, `iop`, `gif`, `gs`, `spu2`, `graphics/vulkan`, `tools/profiler` were header-only minimal structs/interfaces:
  - `DmaController`: Only `TriggerNormalTransfer`; no chain-mode DMA tag walking.
  - `GifTag`: Decoded tag header only; no packet stream decoder (`PACKED`/`REGLIST`/`IMAGE`).
  - `GsState`: Register array only; no framebuffer, pixel storage, or primitive rasterization.
  - `IopRuntime`: No safe RAM read/write accessors or module lookup.
  - `Spu2State`: KeyOn/KeyOff flags only; no SPU2 RAM or audio frame mixing.
  - `VectorUnit`: Missing `VAddBC`/`VMulBC`/`VMAdd`/data memory read/write accessors.
  - `vulkan`: `vk_probe.hpp` probes live GPU on Android, but `IVulkanBackend` had no concrete implementation connected to `GsState`.

### 4.5 Testing, Profiles, CLI & CI
1. **No Differential Testing**: Existing unit tests verified individual functions/decodes but never compared reference interpreter execution against statically recompiled execution across register/HI-LO/memory/branch state.
2. **CLI `benchmark` Used Synthetic Hardcoded Timings**: `CmdBenchmark()` looped 100 times with `16.6ms` constants instead of executing an actual runtime workload.
3. **No `game.toml` Support**: Only `example_homebrew.json` existed.
4. **CLI Binary Name**: Built as `ps2sdk` without a `ps2recomp` alias.
5. **CI**: No Clang build job, no differential test step, limited CLI smoke tests.
6. **Documentation**: `README.md` still said `Current Status: Milestone 1` despite v0.5.0 having M1–M10 code. Only 3 doc files existed (`architecture.md`, `milestones.md`, `references.md`).

## 5. Components Preserved

All working v0.5.0 components are preserved and extended in place:
- `ElfAnalyzer` (ELF32 header/segment/section/symbol/relocation parsing, text/JSON reports)
- `Iso9660Extractor` (zero-copy streaming ISO9660 traversal and `SYSTEM.CNF` `BOOT2` extraction)
- `Logger` and `Result<T>`
- `CfgBuilder`
- Android Kotlin UI + JNI bridge + launcher assets
- CMake + Ninja + Android NDK build structure
