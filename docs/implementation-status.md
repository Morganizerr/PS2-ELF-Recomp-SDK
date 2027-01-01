# PS2-ELF-Recomp-SDK v0.16.5 — Implementation Status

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
| IOP RAM / ELF mapper | Partial | ET_EXEC PT_LOAD mapping and address validation; ET_REL relocation, module initialization and full module ABI incomplete |
| IOP RPC / LOADFILE | Partial / unsupported | Explicitly rejects unsupported LOADFILE paths rather than fabricating success |
| DMA / SIF / VIF / GIF | Partial | Selected packet/dispatch behavior; full hardware timing and service semantics not claimed |
| VU0 / VU1 | Partial | Selected vector/micro-step functionality; full microprogram and timing compatibility not claimed |
| GS | Partial software renderer | Selected framebuffer, primitive and blending behavior |
| Vulkan | Staging / probe | No complete GS Vulkan pipeline and swapchain renderer verified |
| SPU2 | Partial | ADPCM decode and mixer foundations; full hardware compatibility and Android output not verified |
| Android app/JNI | Integration source present | APK/NDK build and device execution not verified in this environment |
| Android native ZIP export | Implemented generator scaffold | Exports generated C++, selected SDK-owned runtime/compiler files, Gradle/NDK/CMake project and reports; does not prove game boot |
| Homebrew Lab | Validation harness | Not a general PS2 emulator and not proof of retail game compatibility |

## Local verification for v0.13.0

- GCC 14.2.0 Release configure/build with warnings-as-errors and GoogleTest disabled: PASS.
- CLI binaries compile and link; CLI version output checked after build.
- Export template host CMake smoke-build with a synthetic generated region: PASS.
- GoogleTest suite: not run; the test-enabled configure attempted to fetch GoogleTest and could not complete in this environment.
- Android Gradle/NDK build: not run; Android SDK/NDK and Gradle are not installed in this environment.
- Retail HMSTH game test: not performed.

## What is required before claiming a standalone game port

1. Complete and test R5900 instruction semantics and direct native ARM64 lowering or prove the generated helper-based code path performs acceptably.
2. Implement relocatable IRX section loading, required MIPS relocations, symbol import/export resolution, module dependencies and verified start/stop ABI.
3. Implement real guest CDVD/FILEIO, IOP services, SIF/RPC and required system modules.
4. Complete VU microprogram execution, GS rendering/Vulkan integration, SPU2 output and the Android game loop.
5. Add legally obtained game assets and verify real entry-point dispatch against homebrew and the user's own retail image.


## v0.13.0 CFG update

Indirect JALR calls, indirect JR/ERET transfers, delay-slot markings, and unmapped control targets are now exposed in the non-destructive reachability report. Dynamic targets remain unresolved.


## v0.16.5 export/build verification update

- Embedded native-port template sources are now synchronized byte-for-byte with the current SDK-owned runtime/compiler files. The export template no longer ships stale EE and R5900 decoder copies.
- Generated-project host smoke build and run: PASS.
- GoogleTest suite: 89/89 PASS.
- Android NDK/Gradle APK build remains unverified in this environment.
- This update fixes packaging consistency; it does not change the partial hardware-compatibility boundaries in the table above.


## v0.16.5 Homebrew Lab diagnostics update

- Homebrew Lab now reports ISO9660 entry count, last successful disc-file read, and LOADFILE request/success/failure counters.
- The last LOADFILE path and exact loader error are exposed when available, so a handshake-only run is distinguishable from a real IRX load attempt.
- Mixed-case `cdrom:` and `cdrom0:` path prefixes are normalized consistently. Invalid path payload bytes are rejected rather than silently concatenated.
- The embedded native-port template was synchronized against the current SDK runtime source; `export_template_smoke.py` now passes.
- This update improves observability and export consistency. It does not claim full IOP module execution, complete game boot, or successful Android APK/device validation.
