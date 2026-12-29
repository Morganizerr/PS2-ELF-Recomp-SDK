# PS2-ELF-Recomp-SDK v0.5.1 Audit & v0.6.0 Dependency Map

**Audit Date:** 2026-12-29  
**Target Upgrade:** v0.5.1 -> v0.6.0  
**Target Platform:** Linux x86_64/ARM64 (host CLI/tests) + Android ARM64 (`arm64-v8a`, Galaxy S9+ SM-G965F, Exynos 9810, Android 10)

## 1. Repository Dependency Map

```text
ps2sdk_common (types, result, logger, game_profile)
  ├── ps2sdk_elf (ELF32 parser, program/section headers, symbols, extract)
  │     └── ps2sdk_cdvd (ISO9660 reader, SYSTEM.CNF parser)
  ├── ps2sdk_mips (R5900 decoder, disassembler, categories)
  │     └── ps2sdk_analysis (CFG builder, function/xref database)   [upgraded in v0.6.0]
  │           └── ps2sdk_ir (typed linear IR + O0/O1/O2 passes)     [new in v0.6.0]
  │                 └── ps2sdk_recompiler (static C++20 codegen)
  ├── ps2sdk_ee (Emotion Engine runtime, interpreter, state save/load)
  ├── ps2sdk_vu (VU0/VU1 vector regs, math, flags, micro-step)
  └── ps2sdk_hw_headers (header-only subsystems)
        ├── runtime/dma (source-chain & normal DMA channels)
        ├── runtime/sif (RPC server & CMD dispatch)
        ├── runtime/iop (R3000A IOP runtime + interpreter)          [upgraded in v0.6.0]
        ├── runtime/vif (VIF packet decoder)                        [new in v0.6.0]
        ├── runtime/gif (GIF PACKED/REGLIST/IMAGE decoder)
        ├── runtime/gs (GS regs, framebuffer, zbuf, scissor, blend) [upgraded in v0.6.0]
        ├── runtime/spu2 (2 MB RAM, ADPCM decoder, ADSR, mixer)     [upgraded in v0.6.0]
        ├── graphics/vulkan (IVulkanBackend, GsVulkanBackend, probe)
        ├── compiler/project (per-game project generator)           [new in v0.6.0]
        └── tools/profiler (perf metrics & summary)

Top-level consumers:
  ├── compiler/cli (ps2recomp / ps2sdk)
  ├── android/native (libps2sdk_native.so JNI bridge)
  ├── android/app (ARM64 Studio Kotlin app, charcoal/amber-gold UI)
  └── tests/unit (GoogleTest unit & differential suites)
```

## 2. Gaps Identified in v0.5.1

| Module | Status in v0.5.1 | Key Gaps Found | v0.6.0 Action |
|--------|------------------|----------------|---------------|
| `compiler/analysis` | Partial | Basic block splitting only; no function database, no call graph, no recursion/xrefs, no jump-table hints. | Add `FunctionInfo`, `CrossReference`, `AnalysisDatabase`, predecessors, recursion & heuristic discovery. |
| `compiler/ir` | Missing | Direct decoded-to-C++20 emission with no IR or optimization passes. | Add typed linear IR + safe `O0`/`O1`/`O2` optimization passes. |
| `compiler/recompiler` | Working | Emits valid C++20 and delay slots; lacks IR stats & optimization level control. | Wire IR builder + optimization stats, add `RecompileOptions`. |
| `runtime/ee` | Working | Strong GPR/HI/LO/COP0/COP1/MMI/interpreter; lacks state serialization (`SaveState`/`LoadState`). | Add binary-safe `EeSnapshot` save/load. |
| `runtime/vu0` | Partial | Basic VAdd/VSub/VMul/VMAdd/VMSub; lacks VDiv/VSqrt/VAbs/VMin/VMax, MAC/status flags, micro-step. | Add flags, div/sqrt/abs/min/max, `ExecuteMicroStep`. |
| `runtime/iop` | Minimal | RAM + register container + module list only; no R3000A instruction execution. | Add R3000A subset interpreter, HI/LO, IRQ status/mask, timers. |
| `runtime/vif` | Missing | No VIF packet decoder between DMA and VU/GIF. | Add `VifPacketDecoder` covering core VIF0/VIF1 commands. |
| `runtime/dma` & `runtime/sif` | Working | Chain DMA tags and SIF RPC/CMD dispatch functional; no dedicated unit tests in v0.5.1. | Add tests covering normal/chain DMA & SIF RPC. |
| `runtime/gs` | Partial | RGBA32 framebuffer, Point/Sprite/Triangle; no depth buffer, scissor, alpha test, blending, line/strip. | Add zbuffer, scissor, alpha test, alpha blend, Line, TriangleStrip/Fan. |
| `runtime/spu2` | Stub mixer | 2 MB RAM & voice struct present; `MixSamples` only wrote silence. | Implement Sony ADPCM block decode, pitch accumulator, ADSR envelope, non-silent stereo mixer. |
| `graphics/vulkan` | Staging | `GsVulkanBackend` stages GS framebuffer; no known-scene test helper. | Add `RenderTestScene()` verification helper; keep `IVulkanBackend` clean for Android `VkDevice`. |
| `compiler/project` | Missing | `init` wrote a single `game.toml` / JSON file only. | Add `ProjectGenerator` producing full per-game project scaffold. |
| `compiler/cli` | Working | Missing `disassemble`, `project-create`, and `--opt` flag. | Add all three and expand `benchmark` across all subsystems. |
| `android/app` | Working UI | Charcoal + amber-gold UI fixed tab clipping in v0.5.1; version still `0.5.1`. | Preserve UI intact, bump version to `0.6.0` (`versionCode = 8`). |

## 3. Environment Constraints (Honest Verification Scope)

- Sandbox has `g++ 12.2.0`, `python3`, `java`, `git`.
- Sandbox does **not** have `cmake`, `ninja`, `clang++`, `libgtest-dev`, `gradle`, or Android NDK.
- All C++20 libraries, CLI, generated C++20 code compilation, and unit/differential tests are verified locally with `g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`.
- Android APK / NDK / Clang CI builds are configured in `.github/workflows/` and must be verified on GitHub Actions.
