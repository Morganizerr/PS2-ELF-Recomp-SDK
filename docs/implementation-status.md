# PS2-ELF-Recomp-SDK v0.10.1 — Implementation Status

This table reports verified behavior, not merely the existence of source files.

| Area | Status | Boundary |
|---|---|---|
| ISO9660 / raw BIN extraction | Implemented foundation | Cooked ISO and supported raw BIN sector layouts; not a complete guest CDVD device |
| ELF32 MIPS analysis | Implemented foundation | ELF metadata, regions, symbols and executable extraction; malformed/obscure ELF variants may remain unsupported |
| R5900 decoder | Partial | Broad core/MMI decoding with explicit unsupported diagnostics; not exhaustive ISA coverage |
| CFG / function analysis | Partial foundation | Static heuristics; indirect control flow and function boundaries are not always recoverable |
| IR and optimizer | Partial | Safe basic passes; not a complete R5900 semantic IR |
| Generated C++ | Partial / interpreter-backed | Calls `EeRuntime` semantic helpers; not direct self-contained ARM64 lowering |
| EE runtime | Partial | Interpreter and selected COP/MMI/syscall behavior; not complete EE hardware compatibility |
| IOP RAM / ELF mapper | Partial | ELF32 MIPS ET_EXEC PT_LOAD mapping, BSS zero-fill, checked KUSEG/KSEG0/KSEG1 aliases, bounds checks and subset R3000A branch delay slots; no ET_REL relocation or module initialization |
| IOP RPC / LOADFILE | Partial / unsupported | Explicitly rejects unsupported LOADFILE instead of fabricating success |
| DMA / SIF / VIF / GIF | Partial | Selected packet/dispatch behavior; full hardware timing and service semantics not claimed |
| VU0 / VU1 | Partial | Selected vector/micro-step functionality; full microprogram and timing compatibility not claimed |
| GS | Partial software renderer | Selected framebuffer, primitive and blending behavior |
| Vulkan | Staging / probe | No complete GS Vulkan pipeline and swapchain renderer verified |
| SPU2 | Partial | ADPCM decode and mixer foundations; full hardware compatibility and Android output not verified |
| Android app/JNI | Integration source present | APK/NDK build and device execution not verified in this environment |
| Project export | Scaffold generator | Produces a CMake project scaffold; does not guarantee a complete standalone game port |
| Homebrew Lab | Validation harness | Not a general PS2 emulator and not proof of retail game compatibility |

## Local verification for v0.10.1

- GCC 14.2.0 Release configure/build with warnings-as-errors: PASS.
- CLI binaries `ps2recomp` and `ps2sdk`: linked and report `0.10.1`.
- Focused IOP loader smoke checks: PASS.
- GoogleTest suite: not run locally.
- Android Gradle/NDK build: not run locally.
- Retail game test: not performed.

## What is required before claiming a standalone game port

1. Complete and test R5900 instruction semantics and direct native ARM64 lowering.
2. Implement relocatable IRX section loading, required MIPS relocations, symbol import/export resolution, module dependencies and verified start/stop ABI.
3. Implement real guest CDVD/FILEIO, IOP services, SIF/RPC and required system modules.
4. Complete GS/VU rendering and SPU2 output integration.
5. Build the exported per-game Android project, then validate it against known homebrew and a legally owned game image.
