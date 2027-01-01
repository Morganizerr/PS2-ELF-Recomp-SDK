# PS2-ELF-Recomp-SDK v0.9.34 Audit

## Scope

This milestone adds a real, bounded IOP ELF segment mapper and a developer-facing path to extract an IOP ELF/IRX from the currently selected ISO/BIN and map its loadable segments into the 2 MiB IOP RAM model.

## Implemented

- ELF32, little-endian, version-1 validation.
- MIPS machine ID validation.
- Program-header table bounds validation.
- `PT_LOAD` file-range and `filesz <= memsz` validation.
- IOP RAM bounds validation (2 MiB address space).
- Entry point must fall inside a loaded segment.
- Segment bytes are copied and BSS tails are zero-filled.
- Module metadata records name, first load address, total mapped memory size, and entry point.
- `HomebrewSession::LoadIopModuleFromDisc()` extracts a named file from the selected ISO/BIN and invokes the mapper.
- Unit tests cover valid mapping, BSS, out-of-range segments, and non-MIPS images.

## Not implemented / not claimed

- IRX relocation processing (`R_MIPS_*` relocations).
- IRX module start/stop routine execution or module state transition to active.
- IOP R3000A complete instruction set, exceptions, caches, interrupts, and scheduler.
- Exact SIF LOADFILE RPC argument/result ABI and automatic LOADFILE dispatch.
- Guest-visible CDVD/FILEIO streaming after boot.
- Native ARM64 recompilation completeness, Vulkan GS rendering, SPU2 output, or standalone APK export.

The explicit disc module mapping API is a validation primitive, not a claim that the game can yet request and load arbitrary modules through its original PS2 runtime. LOADFILE remains unsupported until the exact ABI and module lifecycle are implemented and tested.

## Validation performed for this source package

Host CMake build and standalone IOP loader smoke tests are run before packaging. Android Gradle/NDK build and retail game tests require the user's Android build environment and a real game image and are not represented as passed here.
