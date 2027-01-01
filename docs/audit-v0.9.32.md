# PS2-ELF-Recomp-SDK v0.9.32 — Integration Audit

## Implemented in this update
- The Homebrew Lab load action detects ELF input by the ELF magic bytes.
- Non-ELF input is passed to the ISO9660 reader, which validates the PVD, reads `SYSTEM.CNF`, resolves `BOOT2`, extracts the referenced file and loads the ELF into EE RAM.
- The status report records the source disc image and BOOT2 path so users can distinguish standalone ELF input from an ISO/BIN-derived boot ELF.
- Error paths are explicit for invalid images, missing SYSTEM.CNF, missing BOOT2 and failed extraction.
- Existing ISO/BIN support remains delegated to `Iso9660Extractor` (cooked 2048-byte sectors and its supported raw BIN sector layouts).

## What this does not implement
This update does **not** turn the Homebrew Lab into a complete PS2 retail emulator. After BOOT2 is extracted, the runtime still has no fully guest-visible disc device. The existing `IopRpcHle` still contains placeholder service responses and is not a complete CDVD/FILEIO/LOADFILE implementation. Retail games can request files and modules after boot; those bytes are not yet delivered through a complete IOP RPC + IOP memory + SIF DMA path.

Other incomplete retail requirements remain: PADMAN/MCMAN/LIBSD ABI and state, complete EE/R5900/MMI/COP2 semantics, VIF unpack and VU1 microprogram execution, DMA chain behavior, complete GIF/GS texture/CLUT/framebuffer semantics, synchronization/interrupt timing and SPU2 audio.

## Build and validation
- Host CMake configure/build: PASS with `PS2SDK_BUILD_TESTS=OFF`, `PS2SDK_BUILD_CLI=ON`, and warnings-as-errors enabled.
- Standalone compile-time check of `HomebrewSession`: PASS with `-Wall -Wextra -Wpedantic -Werror`.
- Android Gradle/NDK build: NOT RUN (Android SDK/NDK toolchain is not available in this host validation).
- Device test: NOT RUN.
- Retail game title screen or normal gameplay: NOT VERIFIED.

## User-visible behavior
Selecting an ELF loads that ELF as before. Selecting an ISO/BIN now attempts to extract and load its `SYSTEM.CNF` BOOT2 executable instead of failing immediately with an ELF parser error. The Game Preview can only show pixels produced by the existing partial GS runtime; a retail title screen is not guaranteed until the missing guest CDVD/IOP and graphics subsystems are implemented and tested.
