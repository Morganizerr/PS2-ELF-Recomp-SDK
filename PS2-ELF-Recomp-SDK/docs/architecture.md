# Architecture — PS2 ELF Recomp SDK

## 1. Design Philosophy

**PS2 ELF Recomp SDK** is a modular, ahead-of-time (AOT) **static recompilation SDK** for PlayStation 2 software targeting native **Android ARM64 (`arm64-v8a`)** applications with a **Vulkan** graphics backend.

Core architectural rules:
- **Static Recompilation First**: No dynamic JIT as the primary execution model.
- **No Silent NOPs**: Unsupported instructions or unimplemented hardware operations must emit explicit diagnostics or invoke a clearly identified interpreter fallback.
- **Per-Game Isolation**: Universal compiler and runtime modules never hardcode game-specific addresses or hacks; each game lives in an independent profile (`sdk/profiles/`, `sdk/schemas/game_profile.schema.json`).
- **Host vs. Target Separation**: Compiler/CLI tools build on Linux (x86_64/ARM64); runtime and generated C++ cross-compile cleanly via Android NDK + CMake + Ninja.

## 2. End-to-End Pipeline

```text
PS2 ELF32 Executable
        │
        ▼
[M1] ELF Analyzer (compiler/elf/)
     • Header, sections, segments, symbols, relocations
     • Entry point & executable region validation
     • MIPS instruction extraction & basic branch/JAL discovery
        │
        ▼
[M2] MIPS R5900 Decoder & Disassembler (compiler/mips/)
     • MIPS III + R5900 MMI 128-bit + COP0 + COP1 + delay slots
        │
        ▼
[M3] IR & Static Recompiler (compiler/analysis/, compiler/recompiler/)
     • Basic blocks, CFG, register mapping, safe constant prop/DCE
     • Diagnostics & unsupported instruction reports
        │
        ▼
[M4] ARM64 C++ Code Generation + EE Runtime (runtime/ee/)
     • R5900 register state, Main RAM (32 MB), Scratchpad (16 KB)
     • Exceptions, interrupts, memory access helpers
        │
        ▼
[M5] Hardware Subsystems (runtime/vu0, vu1, iop, dma, sif, cdvd)
        │
        ▼
[M6–M7] Graphics & Audio (runtime/gif, vif, gs, spu2, graphics/vulkan/)
        │
        ▼
[M8–M9] Android Native Host & APK Packaging (android/, sdk/project_generator/)
     • Kotlin launcher, JNI bridge, Vulkan surface, input, saves
```

## 3. Milestone 1 Implemented Modules

| Module | Path | Responsibility |
| --- | --- | --- |
| Common Runtime | `runtime/common/` | Fixed-width types, `Result<T>` error model, endian helpers, thread-safe structured `Logger` |
| ELF32 Analyzer | `compiler/elf/` | Header/section/segment/symbol/relocation parsing, validation, executable region extraction, MIPS word extraction, branch/JAL target discovery, `IsoExtractor` interface & file-kind detection |
| Developer CLI | `compiler/cli/` | `ps2sdk` executable supporting `init`, `extract`, `inspect`, `analyze`, `recompile`, `validate`, `build`, `package`, `benchmark`, `report` |
| Test Suite | `tests/unit/` | GoogleTest suite with clean-room synthetic PS2 ELF32 fixture builder |
| Android Host Shell | `android/` | Gradle (Kotlin DSL) + NDK CMake + API 26 `arm64-v8a` JNI foundation |
| CI/CD | `.github/workflows/` | `linux-build.yml`, `android-build.yml`, `tests.yml`, `release.yml` |

## 4. Planned Performance Focus (Exynos 9810 / Galaxy S9+ SM-G965F)

- Native AArch64 code generation via Clang/NDK with per-profile compiler flags.
- Vulkan resource caching, explicit synchronization, VSync & frame pacing.
- Telemetry hooks (M10): average FPS, 1% low FPS, CPU/GPU utilization, RAM usage, audio underruns, thermal throttling diagnostics.
