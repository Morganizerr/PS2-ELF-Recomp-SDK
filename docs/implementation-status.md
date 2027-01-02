# PS2-ELF-Recomp-SDK v0.16.9 — Implementation Status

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

## Local verification for v0.16.9

- GCC 14.2.0 core/CLI configure and build with warnings-as-errors and GoogleTest disabled: PASS.
- Android native export template source synchronization check: PASS.
- Export template synthetic host CMake build and executable smoke test: PASS.
- Android version/export regression script: PASS.
- GoogleTest suite: NOT RUN in this environment; the test-enabled CMake configure attempted to fetch GoogleTest and timed out.
- Android Gradle/NDK APK build: NOT RUN; Android SDK/NDK toolchain is not available in this environment.
- Retail HMSTH gameplay test: NOT RUN.

## What is required before claiming a standalone game port

1. Complete and test R5900 instruction semantics and direct native ARM64 lowering or prove the generated helper-based code path performs acceptably.
2. Implement relocatable IRX section loading, required MIPS relocations, symbol import/export resolution, module dependencies and verified start/stop ABI.
3. Implement real guest CDVD/FILEIO, IOP services, SIF/RPC and required system modules.
4. Complete VU microprogram execution, GS rendering/Vulkan integration, SPU2 output and the Android game loop.
5. Add legally obtained game assets and verify real entry-point dispatch against homebrew and the user's own retail image.


## v0.13.0 CFG update

Indirect JALR calls, indirect JR/ERET transfers, delay-slot markings, and unmapped control targets are now exposed in the non-destructive reachability report. Dynamic targets remain unresolved.


## v0.16.7 export/build verification update

- Embedded native-port template sources are now synchronized byte-for-byte with the current SDK-owned runtime/compiler files. The export template no longer ships stale EE and R5900 decoder copies.
- Generated-project host smoke build and run: PASS.
- GoogleTest suite: 89/89 PASS.
- Android NDK/Gradle APK build remains unverified in this environment.
- This update fixes packaging consistency; it does not change the partial hardware-compatibility boundaries in the table above.



## v0.16.7 generated-project linkage update

- `ProjectGenerator` now links generated game code against the SDK EE, VU0, VU1, CDVD, MIPS decoder, ELF, analysis, IR, recompiler, and common targets instead of linking only EE/common.
- This corrects an incomplete generated CMake dependency list. It does not implement missing PS2 hardware services or make the generated project independently playable.


## v0.16.9 recompilation readiness gate

The CLI report now includes `functions_analyzed`, unsupported-instruction confidence counts, and `export_ready_for_porting`. The readiness flag is true only when the current report contains zero unsupported instructions; it is a conservative gate, not proof of full PS2 hardware compatibility. `ps2recomp recompile ... --require-complete` exits with status 2 when unsupported instructions remain, while preserving the C++ output and JSON report for inspection.


## v0.16.9 verified HMSTH export findings

- Host SDK/CLI build with GCC 14.2.0 and warnings-as-errors: PASS (GoogleTest disabled for this build).
- Android version/export regression script: PASS.
- Embedded native-port template source synchronization and synthetic host export smoke test: PASS.
- HMSTH BIN input path: BOOT2 `SLUS_202.51` extracted; generated 32.5 MB C++ source.
- HMSTH generated C++ host static-library compile: PASS after fixing conditional-move emission, zero-immediate unsigned compare emission, and suppressing unused-label warnings in generated translation units.
- HMSTH instruction coverage: 359,777 translated; 8,223 unsupported; 4,089 functions analyzed and one executable-region wrapper emitted. Strict readiness gate correctly rejects this export.
- Android Gradle/NDK APK build and device gameplay: NOT RUN. The generated C++ compiling does not make this game port-ready while unsupported instructions and runtime gaps remain.

## v0.16.9 — honest function-emission readiness gate

The HMSTH BIN was recompiled with the host CLI. The current implementation reports 4,089 analyzed functions but emits one region wrapper, alongside 359,777 translated instruction sites and 8,223 unsupported instruction sites. This means the generated C++ is an intermediate analysis artifact, not a complete function-level porting source.

The v0.16.9 readiness gate now requires both zero unsupported instructions and complete function emission. Strict `--require-complete` rejects partial function emission. The generated C++ passed a host C++20 syntax-only check with the project's `-Wno-unused-label` setting; it is not evidence of semantic correctness or playable-game readiness.


## v0.17.0 — HMSTH function-level generation

The HMSTH BIN was recompiled with the updated host CLI. The function analyzer found 4,089 functions and the generator emitted 4,089 separately named C++ function definitions. The generated 32.7 MB C++ translation unit passed a Clang C++20 syntax-only check against the SDK EE runtime headers.

The export is **not port-ready**: 8,223 instruction sites remain unsupported (4,192 SPECIAL, 2,640 COP0, 795 UNKNOWN, 258 REGIMM, 211 COP1, 68 MMI, 59 COP2). Some UNKNOWN encodings visibly resemble embedded data (for example ASCII bytes), so the next work must distinguish code from data before treating every report entry as a real missing instruction implementation. No APK or playable-game claim is made.


## v0.17.1 — unsupported instruction provenance

The recompilation JSON report now preserves confidence, source region, generated function ownership, count, and static CFG reachability, with aggregate reachable/unreachable totals for each unsupported instruction. This is diagnostic metadata only: unsupported instructions remain blocking, and the SDK does not infer that an instruction is data merely because its encoding looks unusual.
