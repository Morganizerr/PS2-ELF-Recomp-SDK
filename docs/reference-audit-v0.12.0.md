# External Source Audit — v0.12.0

Audit date: 2027-01-02  
Audit basis: the seven ZIP archives supplied with the v0.12.0 update request.

## Executive result

All supplied projects were inventoried and reviewed at the source-architecture level. The SDK does **not** vendor their code. The base SDK is MIT-licensed, while PS2Recomp, PCSX2, ARMSX2, and HMAWL are GPL-3.0 projects; the supplied Ultraman Nexus archive did not provide a discoverable root license; Ghidra is Apache-2.0. The safest integration for this release is to improve the SDK's own generated-project exporter and bundle only its existing runtime/compiler source subset.

## Per-project findings

### PS2Recomp

Useful concepts: separate ELF analysis from code generation; separate EE and IOP runtime responsibilities; per-game TOML metadata; function/region maps; syscall, function-dispatch and reporting structure. The implementation is GPL-3.0 and includes desktop-focused code and stubs. It was not copied into the MIT SDK.

### HMAWL-PS2Recomp

Useful concepts: Gradle/Android project organization, CMake/NDK build wiring, and per-game project metadata. This repository is for **Harvest Moon: A Wonderful Life Special Edition**, not **Harvest Moon: Save the Homeland**. Game-specific hooks, offsets, ELF mappings, assets, and patches must not be transferred to HMSTH without an independent analysis of HMSTH's own executable. It is GPL-3.0 and was not copied.

### Ultraman Nexus PS2Recomp

Useful concepts: one example of a game-specific Android project and native build integration. The archive did not establish a clear root redistribution license. No source was copied.

### PCSX2

Useful as a behavioral oracle for EE/R5900, VU, IOP/R3000A, memory, DMA, VIF, GIF, GS, IPU, CDVD, and SPU2. It is an emulator with dynamic recompilation and substantial frontend/platform coupling; it is not directly a static game-port generator. GPL-3.0 source was not copied.

### ARMSX2

Useful for inspecting ARM64-specific CPU/JIT adaptations, NEON/assembly paths, and mobile emulator tradeoffs. It remains an emulator fork of PCSX2 rather than a direct ARM64 AOT backend for static recompilation. GPL-3.0 source was not copied.

### Ghidra

Useful as an optional external analysis tool for MIPS disassembly, ELF structure, relocation, symbol and function discovery. It is a desktop reverse-engineering suite, not an Android game runtime dependency. Apache-2.0 source was not copied or embedded.

## Applied changes in v0.12.0

1. Added an Android app action named **Export Android Native Port (.zip)**.
2. ISO/BIN selections are sent through the existing BOOT2 ELF extraction function before the recompiler runs. A standalone ELF input remains supported.
3. The new exporter reads an embedded template from the SDK APK and writes a separate Gradle + Android NDK + CMake project.
4. The template bundles the SDK's existing MIT-licensed runtime/compiler subset: common, EE, VU0/VU1, CDVD, MIPS decoder, required ELF headers, and supporting headers.
5. Generated `region_*` functions are extracted intact and written as separate C++ translation units, rather than being arbitrarily split at line counts.
6. The generated archive includes `game.toml`, `regions.hpp`, `game_config.hpp`, analysis/trap reports, a port-status table, README, an Android Gradle project, and a GitHub Actions APK workflow.
7. Added explicit report fields showing that gameplay is unverified and game assets are not embedded.

## Known gaps — not represented as complete

- C++ output still calls the SDK's `EeRuntime` semantic helpers. This is not proof of a direct ARM64 instruction-by-instruction AOT backend.
- Some function calls dispatch through the current runtime path; the full game function/address dispatch and guest calling convention are not verified end-to-end.
- Unsupported R5900/COP/MMI/VU operations remain and must not be replaced by NOPs.
- IOP IRX relocations, module dependencies, LOADFILE, system services, and full guest disc file I/O are incomplete.
- VU0/VU1 microprogram behavior and timing are partial.
- A complete GS Vulkan renderer, Android frame/input loop, and SPU2 Android output are not verified.
- The export does not embed the commercial ELF, disc image, BIOS, or game data assets. It records the BOOT2 ELF filename and C++ analysis but does not package the user's binary.
- Android Gradle/NDK build and retail HMSTH gameplay were not verified in this environment.

## Decision

The v0.12.0 release is an **exporter and project-scaffolding upgrade**, not a finished HMSTH recompilation. It creates a more portable, separately buildable native Android project from the current compiler output, while accurately reporting all unimplemented compatibility work.
