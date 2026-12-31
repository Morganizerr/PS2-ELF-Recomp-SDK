# Reference Projects and Architectural Analysis

This document fulfills the mandatory pre-Milestone 1 research task for **PS2 ELF Recomp SDK**. All design decisions below derive from inspecting public reference repositories and official platform documentation. No copyrighted PS2 BIOS images, commercial game executables, or proprietary SDK code are used or copied.

---

## 1. Primary Static Recompilation Reference: PS2Recomp

- **Repository**: https://github.com/ran-j/PS2Recomp
- **License**: GPL-3.0
- **Relevant Directories & Components**:
  - `ps2xAnalyzer` (and Ghidra export helpers such as `ps2xRecomp/tools/ghidra/ExportPS2Functions.java`)
  - `ps2xRecomp` — reads TOML configuration + PS2 ELF, decodes MIPS R5900 instructions, emits C++ source files (single- or multi-file)
  - `ps2xRuntime` — guest memory model, function dispatch table, syscall dispatch, basic GS/VU/file stubs, `ps2xRuntime/include/game_overrides.h`
  - `ps2xIOP` — R3000A IRX execution, virtual IOP kernel, generic HLE fallbacks
  - `ps2xTest` — test scaffolding
- **Concepts to Reuse Conceptually**:
  - Separating ELF analysis, static code generation, EE runtime, and IOP/IRX runtime into distinct modules.
  - Explicit per-game configuration (TOML/JSON) describing function overrides, patches, stubs, and region/serial metadata.
  - Supporting address-bound function overrides for stripped retail ELFs alongside symbol-based analysis.
  - Providing a clean `.recomp.json`-style metadata descriptor for game projects.
- **Known Limitations**:
  - Primarily targets desktop/PC native ports rather than Android ARM64 / Vulkan mobile constraints (such as Exynos 9810 thermals, memory bandwidth, and touch/gamepad input).
  - Relies heavily on external Ghidra export scripts for retail/stripped function discovery instead of having a built-in extensible static analyzer pipeline.
  - Experimental status with partial hardware accuracy and HLE-heavy stubs for GS/VU/SPU2.
- **Proposed Improvements in PS2 ELF Recomp SDK**:
  - Clean-room **C++20** modular SDK with explicit `Result<T>` error handling, structured logging, and zero silent NOP-ing of unsupported instructions.
  - Built-in **ELF32 analyzer** producing structured diagnostics, symbol/relocation maps, executable region bounds, and initial branch/JAL function boundary discovery (while still welcoming optional Ghidra-exported maps in later milestones).
  - First-class **Android ARM64 (`arm64-v8a`)** and **Vulkan** backend architecture designed from day one.
  - Strict milestone-gated testing with GoogleTest comparing translated execution against an independent reference model.

---

## 2. PS2 Hardware Behavioral Reference: PCSX2

- **Repository**: https://github.com/PCSX2/pcsx2
- **License**: GPL-3.0
- **Relevant Directories & Components**:
  - `pcsx2/R5900*` — Emotion Engine R5900 instruction semantics, COP0/COP1, MMI 128-bit integer ops, exceptions
  - `pcsx2/VU*` & `pcsx2/Memory.cpp` — VU0/VU1 micro/macro memory windows (`0xfff` vs `0x3fff`), flags, pipelines, clamping modes (`Pcsx2Config.cpp`)
  - `pcsx2/GS/` — Graphics Synthesizer registers, GIF packet decoding, CLUT, texture cache, alpha blending, render targets
  - `pcsx2/IPU/`, `pcsx2/CDVD/`, `pcsx2/SPU2/`, `pcsx2/R3000A*` — supporting hardware subsystems
- **Concepts to Reuse Conceptually**:
  - Accurate architectural state layouts for EE GPRs (128-bit), HI/LO/HI1/LO1, SA, COP0/COP1, and VU registers.
  - Exact memory map behavior (Main RAM, Scratchpad, VU0/VU1 micro/data mirrors, hardware I/O ranges).
  - Precision/clamping profiles for EE FPU and VU floating-point arithmetic.
- **Known Limitations (for Static Recomp)**:
  - PCSX2 is designed around a dynamic recompiler (JIT) and desktop emulator frontend, not AOT static recompilation to C++ / Android APKs.
  - Tightly coupled emulator internals make direct code reuse unsuitable for a clean, modular static-recompilation SDK.
- **Proposed Improvements**:
  - Use PCSX2 purely as a **behavioral and compatibility oracle** while building independent, cleanly interfaced runtime modules suitable for static C++ linking and mobile ARM64 targets.

---

## 3. Reverse Engineering Reference: Ghidra

- **Repository**: https://github.com/NationalSecurityAgency/ghidra
- **License**: Apache-2.0
- **Relevant Directories & Components**:
  - `Ghidra/Processors/MIPS/src/main/java/ghidra/app/util/bin/format/elf/relocation/MIPS_ElfRelocationHandler.java`
  - MIPS disassembly definitions, ELF loader, control-flow graph recovery, symbol/cross-reference analysis
- **Concepts to Reuse Conceptually**:
  - Standards-compliant ELF32 parsing and MIPS relocation type handling (`R_MIPS_*`).
  - Separation between structural parsing (sections/segments/symbols) and semantic recovery (basic blocks, branch targets, function boundaries).
- **Known Limitations**:
  - Requires JVM / heavy desktop GUI environment (not embeddable directly into a lightweight C++20 CLI or CI container).
- **Proposed Improvements**:
  - Implement a fast, dependency-free C++20 ELF32 analyzer inside `compiler/elf/` for automated CLI and CI workflows, while keeping schemas compatible with optional external symbol/function maps exported from Ghidra.

---

## 4. Static Recompilation Architecture Reference: N64Recomp

- **Repository**: https://github.com/N64Recomp/N64Recomp
- **License**: MIT (runtime companion `N64ModernRuntime` is GPL-3.0; `rt64` renderer is MIT)
- **Relevant Concepts**:
  - Clean AOT pipeline: Binary/ELF -> Decoder -> Function/Control-Flow -> C/C++ Codegen -> Linked Native Executable.
  - Strictly separating the **recompiler tool** from the **per-game generated output** and the **reusable runtime library**.
  - Pinning tool/runtime revisions and avoiding trusting opaque prebuilt Windows binaries.
- **Known Limitations**:
  - Tailored to N64 MIPS R4300i and RSP; lacks PS2-specific R5900 128-bit MMI, VU0/VU1, dual-CPU EE/IOP, GIF/VIF, and GS semantics.
  - Retail ROM workflows still often depend on external symbol metadata dumps.
- **Proposed Improvements**:
  - Adapt the clean recompiler/runtime/profile separation for PS2 EE + IOP + VU + GS and add native Android APK project generation templates.

---

## 5. Platform & Toolchain References

| Component | Official Source | Role in PS2 ELF Recomp SDK |
| --- | --- | --- |
| Android NDK | https://developer.android.com/ndk | Cross-compiling C++20 runtime & generated ARM64 code for `arm64-v8a` (API 26+) |
| Vulkan Docs | https://docs.vulkan.org/ | Mobile GPU rendering backend, swapchain, frame pacing, synchronization |
| Vulkan Headers | https://github.com/KhronosGroup/Vulkan-Headers | Khronos standard C/C++ Vulkan definitions |
| GoogleTest | https://github.com/google/googletest | Unit, instruction, integration, and regression testing |

---

## 6. Key Deviations from Reference Architectures

1. **No JIT as Primary Execution Model**: Strictly AOT static recompilation to native ARM64 C++ (with explicit interpreter fallback only for unsupported/dynamic regions).
2. **Independent Clean-Room Implementation**: No GPL source code copied from PS2Recomp or PCSX2; this SDK is authored independently in C++20 (MIT License).
3. **Android/Mobile First**: Target profile anchored on `arm64-v8a`, Android API 26+, Vulkan, and Samsung Exynos 9810 (`SM-G965F`).
4. **Milestone-Gated Honesty**: Unimplemented M2–M10 commands explicitly fail with clear milestone diagnostics rather than returning silent no-ops or stubbed success.
