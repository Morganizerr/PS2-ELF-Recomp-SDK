# PS2-ELF-Recomp-SDK v0.14.2

Open-source PlayStation 2 static recompilation SDK targeting **Android ARM64 (`arm64-v8a`)** (tested design target: Samsung Galaxy S9+ SM-G965F, Exynos 9810, Android 10 / Samsung DeX) with a clean host Linux C++20 CLI and automated test suite.

> **Legal Notice:** This repository contains **zero** copyrighted PS2 BIOS files, game ISOs, game executables, or proprietary assets. Supply only legally obtained homebrew or personal backups.

## Architecture Pipeline

```text
ELF32 / ISO9660 -> ElfAnalyzer -> R5900Decoder -> FunctionAnalyzer (CFG + Xrefs)
  -> IrBuilder (Typed Linear IR + O0/O1/O2) -> StaticRecompiler (C++20)
  -> EeRuntime + VU0/VU1 + IOP + DMA + SIF + VIF + GIF + GS + Vulkan + SPU2
```

## Key Modules

| Module | Status | Notes |
|--------|--------|-------|
| `compiler/elf` | Implemented | ELF32 LE MIPS loader, program/section headers, symbols, relocations |
| `runtime/cdvd` | Implemented | ISO9660 parser for cooked ISO 2048-byte sectors and raw BIN 2352/2448-byte sectors (Mode 1/Mode 2), directory traversal, file extraction, `SYSTEM.CNF` |
| `compiler/mips` | Implemented (core + MMI) | R5900 decoder & disassembler with explicit unsupported diagnostics |
| `compiler/analysis` | Implemented | CFG predecessors, function discovery, xrefs, recursion, jump-table hints, indirect-transfer uncertainty telemetry |
| `compiler/ir` | Implemented | Typed linear IR with safe `O0`/`O1`/`O2` passes |
| `compiler/recompiler` | Partial | C++20 codegen with EE semantic helpers; not direct native ARM64 lowering |
| `runtime/ee` | Implemented | GPR/HI/LO/COP0/COP1/MMI, interpreter fallback, `SaveState`/`LoadState` |
| `runtime/vu0` | Partially implemented | VF/VI/ACC/Q/P/I, flags, `VDiv`/`VSqrt`/`VClipW`, micro-step FMAC |
| `runtime/iop` | Partially implemented | Alias-checked 2 MB RAM, R3000A subset interpreter with common branch delay slots, IRQ status/mask, timers |
| `runtime/dma`, `runtime/sif` | Implemented | Normal & source-chain DMA tags, SIF RPC/CMD dispatch |
| `runtime/vif`, `runtime/gif` | Implemented (core) | VIF command/MPG/DIRECT/UNPACK & GIF PACKED/REGLIST/IMAGE |
| `runtime/gs` | Partially implemented | RGBA32 FB, 32-bit zbuf, scissor, alpha test, alpha blend, primitives |
| `graphics/vulkan` | Staging backend | `IVulkanBackend` + `GsVulkanBackend::RenderTestScene()` (160x120 pass) |
| `runtime/spu2` | Partially implemented | 2 MB RAM, Sony VAG/ADPCM block decoder, ADSR release, stereo mixer |
| `compiler/project` | Implemented | Per-game project scaffold (`game.toml`, `CMakeLists.txt`, `generated_game.cpp`) |
| `android/` | Partially implemented | Matte charcoal + amber-gold ARM64 Studio; JNI integration present, APK build still requires CI/device verification |

## CLI Usage

```bash
ps2recomp --version
ps2recomp init --id SLUS_000.00 --region NTSC-U --title "Homebrew"
ps2recomp inspect <file.elf|disc.iso|disc.bin>
ps2recomp dependencies <disc.iso|disc.bin> --json --out dependencies.json
ps2recomp analyze <file.elf>
ps2recomp disassemble <file.elf> --limit 64
ps2recomp recompile <file.elf|disc.iso|disc.bin> --out generated_game.cpp
ps2recomp project --id SLUS_000.00 --title "Homebrew" --out my_game_project
ps2recomp benchmark
```

## Recompilation boundary and current limitations

The current `StaticRecompiler` emits C++20 functions that call `EeRuntime` semantic helpers. The Android NDK can compile this C++ into ARM64 machine code, but the generated output still depends on the EE runtime helper layer; it is not yet a fully self-contained direct R5900-to-ARM64 translator. Homebrew Lab instruction telemetry measures its own runtime path and does not prove generated C++ was built or executed.

The `dependencies` command inventories disc files and candidate ELF/IRX modules. It does not yet resolve runtime module imports/exports or prove load order. LOADFILE RPC is explicitly unsupported until a real IOP module loader exists; this avoids returning a fake success for modules that were never loaded.

See `docs/audit-v0.14.2.md` for this update's scope and verification boundaries.

## Verification Summary (v0.14.2)

- **Linux Release build:** verified with GCC 14.2.0, C++20, `-Wall -Wextra -Wpedantic -Werror`; `ps2recomp` and `ps2sdk` linked successfully after v0.14.2 control-flow fixes.
- **GoogleTest:** not run in this environment; GoogleTest was not available locally and FetchContent configuration could not complete. New regression tests are included for CI.
- **Android APK / NDK:** not built in this environment; CI configuration is not proof of a successful APK.
- **IOP loader:** PT_LOAD ELF32/MIPS ET_EXEC mapping is supported with segment bounds, overlap, alignment, duplicate-name and IOP RAM alias validation. Relocatable IRX (ET_REL), symbol resolution, relocation and module start/stop remain unsupported.
- **Native recompilation:** generated C++ is compiled by the host/Android compiler but still calls `EeRuntime` semantic helpers. This is an interpreter-backed C++ translation layer, not a direct/self-contained R5900-to-ARM64 code generator.
- **Graphics/audio:** GS software path, Vulkan staging/probe, and SPU2 foundations are partial. A complete GS Vulkan renderer, VU microprogram compatibility and Android audio output are not claimed.
- **Game compatibility:** no retail-game boot or gameplay is claimed. Homebrew Lab is a validation harness, not the final game runtime.

## Android Native Port ZIP Export (v0.14.2)

The Android app can export a self-contained per-game Android/NDK project ZIP from a selected PS2 ELF or directly from an ISO/BIN by extracting the `SYSTEM.CNF` BOOT2 ELF first. The archive contains generated C++ region files, the SDK's MIT-licensed runtime source subset, Android Gradle/CMake scaffolding, a GitHub Actions ARM64 build workflow, and analysis reports. It intentionally does not bundle commercial game images, BIOS files, or game assets.

**Important:** this output is a buildable native project scaffold, not a claim of complete playable PS2 compatibility. See `docs/native-port-export.md` and the generated `PORTING_STATUS.md` for missing runtime/gameplay gates. Generated code still uses `EeRuntime` semantic helpers; full native game dispatch, IOP/IRX services, VU microprogram execution, GS rendering, and SPU2 Android output remain incomplete or unverified.
