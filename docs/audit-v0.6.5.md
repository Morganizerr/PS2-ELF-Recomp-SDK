# v0.6.5 Technical Audit — R5900 Accuracy & ELF-Aware Analysis

## Summary of Changes

1. **ELF-Aware Code vs Data Separation (`compiler/elf/`)**
   - Added `CodeConfidence` enum (`ConfirmedCode`, `ProbableCode`, `UnknownRegion`, `DataExcluded`) and `CodeConfidenceToString()`.
   - Added `confidence` and `from_section_header` to `ExecutableRegion`, plus `ExcludedDataRegion` tracking (`excluded_data_regions`, `excluded_data_bytes`) on `ElfAnalysisResult`.
   - `ElfAnalyzer::AnalyzeBuffer` now prefers `SHF_ALLOC | SHF_EXECINSTR` section headers **first** (`ConfirmedCode`) so `.rodata`, `.data`, string tables, and floating-point constants co-located inside `PT_LOAD | PF_X` segments are no longer falsely decoded as MIPS instructions.
   - Stripped ELFs without executable section headers fall back to `PT_LOAD | PF_X` segments explicitly tagged `ProbableCode`.

2. **R5900 Instruction Implementations (`compiler/mips/`, `compiler/ir/`, `runtime/ee/`, `compiler/recompiler/`)**
   - Added `0x2C: SDL` and `0x2D: SDR` (little-endian unaligned 64-bit stores matching `LDL`/`LDR` semantics) in decoder, disassembler, IR classifier, `EeRuntime` interpreter/helpers (`ExecSdl`, `ExecSdr`), and C++20 code generator.
   - Added `REGIMM rt=0x18 (24): MTSAB` and `REGIMM rt=0x19 (25): MTSAH` (non-branch shift-amount register setters; `is_branch=false`, `has_delay_slot=false`).
   - Added `SA` register state (`GetSa`/`SetSa`) to `EeRuntime`, `Reset()`, and `EeSnapshot` save/load state.

3. **Categorized Unsupported Instruction Reporting (`compiler/recompiler/`)**
   - Extended `UnsupportedInstructionRecord` with `confidence`, `source_region`, `function_name`, and `count`.
   - Added `confirmed_unsupported`, `probable_unsupported`, `unknown_unsupported`, `excluded_data_regions`, and `excluded_data_bytes` to `RecompileOutput`.
   - Updated generated C++20 banner to `v0.6.5`.

4. **Version & Build Sync**
   - Bumped SDK version to `0.6.5` across `CMakeLists.txt`, `compiler/cli/src/main.cpp`, `compiler/recompiler/src/recompiler.cpp`, `compiler/project/include/ps2sdk/project/project_generator.hpp`, `android/app/build.gradle.kts` (`versionCode = 13`), `android/native/native_bridge.cpp`, `MainActivity.kt`, and `tests/unit/test_differential.cpp`.
   - Preserved `android/native/CMakeLists.txt` (includes `compiler/ir/src/ir.cpp`, `runtime/vu1/src/vu1_runtime.cpp`, and all required headers) and existing matte obsidian charcoal + amber-gold Android Studio UI.

## Verification

- **Linux Release-equivalent compile (`g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`):**
  - `ps2recomp --version` -> `ps2recomp 0.6.5` (0 warnings).
  - Unit & differential tests across all 7 test files (including new `tests/unit/test_v065_accuracy.cpp`): **all passed** (note: `test_disc_bin.cpp` uses real-GTest short-circuiting `ASSERT_TRUE(x.Ok()) << x.GetError().message` and passed 2/2 when run with standard short-circuit check).
- **Android ARM64 / NDK / Gradle APK:** Not compiled inside this offline Linux sandbox (no Android NDK/Gradle/Clang installed). Verify APK build via GitHub Actions CI after pushing to `main`.
- **Known Limitations:** Not all R5900 COP2/VU0 macro instructions or MMI encodings are translated yet; genuine unsupported instructions continue to emit diagnostic traps rather than silent NOPs.
