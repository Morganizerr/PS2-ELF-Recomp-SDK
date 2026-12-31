# Milestones & Verification Status

| Milestone | Scope | Status | Notes |
| --- | --- | --- | --- |
| **Pre-M1** | Reference analysis (`docs/references.md`) | **Completed** | Grounded in PS2Recomp, PCSX2, Ghidra, N64Recomp, Android NDK, Vulkan, GoogleTest |
| **M1** | Foundation, CMake C++20, ELF32 analyzer, logger, CLI, CI, Android shell | **Completed & Unit-Tested** | Verified via `g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror` |
| **M2** | MIPS R5900 decoder & disassembler (`compiler/mips/`) | **Completed & Unit-Tested** | MIPS III core, COP0/COP1 subset, R5900 MMI 128-bit, delay slot metadata |
| **M3** | CFG recovery & static recompiler (`compiler/analysis/`, `compiler/recompiler/`) | **Completed & Unit-Tested** | Emits C++20 with delay-slot preservation & explicit unsupported traps (zero silent NOP) |
| **M4** | Emotion Engine runtime (`runtime/ee/`) | **Completed & Unit-Tested** | 128-bit GPRs, 32 MB RAM + 16 KB Scratchpad, MMI ops, syscall/unsupported hooks, reference interpreter |
| **M5** | Hardware subsystems (`vu0`, `dma`, `sif`, `iop`, `cdvd`) | **Core Completed & Unit-Tested** | VU0/VU1 math & microprogram loader, 10-ch DMAC, SIF RPC, IOP RAM, ISO9660 PVD root listing |
| **M6** | GIF/GS & Vulkan backend interface (`runtime/gif`, `runtime/gs`, `graphics/vulkan`) | **Core Interfaces & Packet/Reg Decoders Implemented** | Real `VkDevice`/`VkPipeline` rendering requires Android NDK + Vulkan headers + hardware GPU |
| **M7** | SPU2 audio state (`runtime/spu2`) | **Core State Implemented** | 2-core x 24-voice state & underrun tracking; Android AAudio/Oboe sink pending device integration |
| **M8–M9** | Android Kotlin launcher, JNI bridge, Gradle `arm64-v8a` | **Foundation Implemented** | Built by `.github/workflows/android-build.yml` (JDK 17, NDK 26.3, API 26+) |
| **M10** | Profiler & telemetry (`tools/profiler`) | **Completed & Unit-Tested** | Avg FPS, 1% low FPS, RAM, audio underruns, thermal throttling tracking |

## Known Limitations (Honest Disclosure)

1. Full retail PS2 game compatibility requires expanding R5900/VU1 instruction coverage, complete IRX/IOP emulation, and binding `IVulkanBackend` to live Vulkan pipelines (`Vulkan-Headers`) on target hardware (Exynos 9810 / Galaxy S9+ `SM-G965F`).
2. `ps2sdk package` requires JDK 17, Android SDK, and Android NDK installed (automatically configured in `.github/workflows/android-build.yml`).
3. ISO9660 currently lists root directory entries; recursive directory traversal and file extent extraction are the next CDVD increment.
