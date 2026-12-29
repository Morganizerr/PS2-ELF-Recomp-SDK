# Changelog

All notable changes to **PS2-ELF-Recomp-SDK** are documented in this file.

## [0.6.0] - 2026-12-29

### Added
- **Audit & Dependency Map**: `docs/audit-v0.5.1.md` and `docs/implementation-status.md`.
- **Advanced Function & CFG Analyzer (`compiler/analysis`)**: Added `BasicBlock::predecessors`, `XrefKind`, `CrossReference`, `FunctionInfo`, `AnalysisDatabase`, and `FunctionAnalyzer::Analyze()` with symbol hints, direct/indirect calls, return detection, recursion detection, and jump-table candidate hints.
- **Typed Linear IR & Safe Optimizer (`compiler/ir`)**: Added `IrOp`, `IrInstr`, `IrBasicBlock`, `IrFunction`, `IrModule`, `IrBuilder::Build()`, and configurable `OptLevel::{O0, O1, O2}` passes (dead NOP removal outside delay slots, dead writes to `$zero`, redundant self-move elimination, and safe intra-block constant folding invalidated on branches/calls/loads/system/unsupported ops).
- **EE State Serialization (`runtime/ee`)**: Added `EeSnapshot`, `EeRuntime::SaveState()`, and `EeRuntime::LoadState()`.
- **VU0/VU1 Upgrades (`runtime/vu0`)**: Added `VuStatusFlags`, `MacFlags`, `ClipFlags`, `VAbs`, `VMin`, `VMax`, `VDiv`, `VSqrt`, `VRsqrt`, `VClipW`, `ExecuteMicroStep()`, and `RunMicroProgram()`.
- **IOP R3000A Subset Interpreter (`runtime/iop`)**: Added HI/LO, interrupt status/mask registers, timers, `StepInstruction()`, and `RunSteps()`.
- **VIF Packet Decoder (`runtime/vif`)**: Added `VifCmd`, `VifCode`, `VifState`, and `VifPacketDecoder::DecodeWords()` supporting `STCYCL`, `OFFSET`, `BASE`, `ITOP`, `STMOD`, `MSKPATH3`, `MARK`, `STMASK`, `STROW`, `STCOL`, `MPG`, `MSCAL`/`MSCALF`/`MSCNT`, `DIRECT`/`DIRECTHL`, and `UNPACK` length decoding.
- **GS Depth/Scissor/Alpha/Blend (`runtime/gs`)**: Added 32-bit `zbuffer`, `SCISSOR_1`, `TEST_1` (ATE/ATST/AREF/ZTE/ZTST), `ALPHA_1` blending, `Line`, `LineStrip`, `TriangleStrip`, and `TriangleFan` rasterization.
- **Vulkan Known-Scene Staging Verification (`graphics/vulkan`)**: Added `GsVulkanBackend::RenderTestScene()` returning `TestSceneResult` with center/corner pixel verification.
- **SPU2 ADPCM Decoder & Stereo Mixer (`runtime/spu2`)**: Replaced silence stub with Sony PS2 VAG/ADPCM 16-byte block decoder (`DecodeAdpcmBlock`), voice pitch phase accumulator, ADSR release phase, and non-silent stereo PCM mixing.
- **Per-Game Project Generator (`compiler/project`)**: Added `ProjectGenerator::Generate()` producing `game.toml`, `CMakeLists.txt`, `src/generated_game.cpp`, `include/game_config.hpp`, `reports/analysis.json`, `assets/`, and `logs/`.
- **CLI v0.6.0 (`compiler/cli`)**: Added `disassemble`, `project`, and expanded `benchmark` across EE, VU0, IOP, VIF, GS, Vulkan test scene, and SPU2 ADPCM.
- **Tests (`tests/unit/test_v060_subsystems.cpp`)**: Added 9 new unit tests bringing total to 28/28 passing tests under `g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`.

### Changed
- Integrated `compiler/ir` and `AnalysisDatabase` into `StaticRecompiler` (`RecompileOptions` with default `OptLevel::O1`).
- Synchronized version to `0.6.0` (`versionCode = 8` on Android) across CMake, CLI, recompiler banner, Vulkan probe, Android Gradle, JNI bridge, and `MainActivity.kt` (charcoal + amber-gold UI preserved intact).

### Known Limitations
- Hardware `VkDevice`/`VkSwapchain` rendering is abstracted behind `IVulkanBackend`; headless Linux tests validate the GS-connected staging backend (`GsVulkanBackend`).
- Android APK/NDK compilation and Clang CI require GitHub Actions or a local NDK toolchain (not installed in the sandbox VM).

## [0.5.1] - 2026-12-29
- Initial v0.5.1 release with upgraded R5900 decoder/recompiler, differential tests, charcoal + amber-gold Android Studio UI fix, and unified `game.toml` CLI workflow.
