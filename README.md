# PS2-ELF-Recomp-SDK v0.9.34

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

See `docs/audit-v0.9.34.md` for this update's scope and verification boundaries.

## Verification Summary (v0.6.4)

- **Linux Release build:** verified locally; CLI targets `ps2recomp` and `ps2sdk` linked successfully. The v0.6.4 Linux Release build completed with `PS2SDK_BUILD_TESTS=OFF` and `PS2SDK_WARNINGS_AS_ERRORS=ON` (`-Wall -Wextra -Wpedantic -Werror`).
- **Disc input smoke tests:** generated minimal cooked ISO, raw 2352-byte Mode 1 BIN, and raw 2352-byte Mode 2/Form 1 BIN fixtures; all listed ISO9660 entries, extracted a synthetic BOOT2 ELF, and generated C++20 output through the CLI. Regression tests for cooked ISO and raw BIN were added; the GoogleTest suite itself was not run locally.
- **GoogleTest:** not run in this verification environment. CI or a host with GoogleTest is still required for the complete unit suite.
- **Android APK / NDK:** configured in GitHub Actions but not built in the local audit environment. Do not treat workflow configuration as proof of a successful APK.
- **Vulkan:** current `GsVulkanBackend` is a software GS framebuffer/staging backend. It does not implement GPU GS rendering or swapchain presentation.
- **Game compatibility:** no commercial PS2 game compatibility is claimed. Use synthetic/homebrew ELF tests first.


## v0.6.4 — ISO and raw BIN disc input

- CLI `recompile` now accepts a direct ELF32 file or a PS2 ISO/raw BIN disc image. For disc images it reads `SYSTEM.CNF`, extracts the `BOOT2` ELF, and recompiles that executable. Disc images are streamed sector-by-sector; the CLI does not load multi-gigabyte images into RAM.
- CDVD extraction recognizes cooked 2048-byte ISO sectors and raw 2352/2448-byte BIN sectors (Mode 1 offset 16; Mode 2/Form 1 offset 24).
- Android file classification and BOOT2 extraction accept the same raw BIN layouts; the file picker remains format-agnostic.
- This release does **not** claim complete R5900/VU0/MMI coverage. The unsupported report remains authoritative and must be reduced by implementing and testing instruction semantics, not by suppressing diagnostics.
