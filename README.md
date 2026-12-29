# PS2-ELF-Recomp-SDK v0.6.0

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
| `runtime/cdvd` | Implemented | ISO9660 parser, directory traversal, file extraction, `SYSTEM.CNF` |
| `compiler/mips` | Implemented (core + MMI) | R5900 decoder & disassembler with explicit unsupported diagnostics |
| `compiler/analysis` | Implemented | CFG predecessors, function discovery, xrefs, recursion, jump-table hints |
| `compiler/ir` | Implemented | Typed linear IR with safe `O0`/`O1`/`O2` passes |
| `compiler/recompiler` | Implemented | C++20 codegen preserving branch delay slots + IR/opt stats |
| `runtime/ee` | Implemented | GPR/HI/LO/COP0/COP1/MMI, interpreter fallback, `SaveState`/`LoadState` |
| `runtime/vu0` | Partially implemented | VF/VI/ACC/Q/P/I, flags, `VDiv`/`VSqrt`/`VClipW`, micro-step FMAC |
| `runtime/iop` | Partially implemented | 2 MB RAM, R3000A subset interpreter, IRQ status/mask, timers |
| `runtime/dma`, `runtime/sif` | Implemented | Normal & source-chain DMA tags, SIF RPC/CMD dispatch |
| `runtime/vif`, `runtime/gif` | Implemented (core) | VIF command/MPG/DIRECT/UNPACK & GIF PACKED/REGLIST/IMAGE |
| `runtime/gs` | Partially implemented | RGBA32 FB, 32-bit zbuf, scissor, alpha test, alpha blend, primitives |
| `graphics/vulkan` | Staging backend | `IVulkanBackend` + `GsVulkanBackend::RenderTestScene()` (160x120 pass) |
| `runtime/spu2` | Partially implemented | 2 MB RAM, Sony VAG/ADPCM block decoder, ADSR release, stereo mixer |
| `compiler/project` | Implemented | Per-game project scaffold (`game.toml`, `CMakeLists.txt`, `generated_game.cpp`) |
| `android/` | Implemented (UI preserved) | Matte charcoal + amber-gold ARM64 Studio, 6 JNI bindings, v0.6.0 |

## CLI Usage

```bash
ps2recomp --version
ps2recomp init --id SLUS_000.00 --region NTSC-U --title "Homebrew"
ps2recomp inspect <file.elf|disc.iso>
ps2recomp analyze <file.elf>
ps2recomp disassemble <file.elf> --limit 64
ps2recomp recompile <file.elf> --out generated_game.cpp
ps2recomp project --id SLUS_000.00 --title "Homebrew" --out my_game_project
ps2recomp benchmark
```

## Verification Summary (v0.6.0)

- **Linux `g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`:** 0 warnings, 0 errors.
- **Unit & Differential Tests:** 28/28 passed, 0 assertion failures.
- **Android APK / NDK / Clang CI:** Configured in `.github/workflows/`; must run on GitHub Actions (Android NDK/Gradle/Clang are not pre-installed in the offline build sandbox).
