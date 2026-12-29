# v0.6.4 implementation audit

## Implemented in this patch

- ISO9660 PVD detection supports 2048-byte cooked sectors and raw 2352/2448-byte sectors (Mode 1 payload offset 16 or Mode 2/Form 1 payload offset 24).
- Directory and file extents are read as logical 2048-byte user-data streams, including extents crossing sector boundaries.
- CLI `recompile` accepts direct ELF32 files and PS2 ISO/BIN images. Disc images are read by the CDVD extractor, `SYSTEM.CNF` is parsed, and the declared BOOT2 file is extracted for ELF analysis and recompilation. The full disc image is not buffered in RAM.
- CLI `inspect` recognizes disc images. Android classification probes enough bytes to recognize raw BIN PVD descriptors; its existing BOOT2 extraction action uses the updated CDVD reader.

## Verification performed

- Linux Release CMake build completed for `ps2recomp` and `ps2sdk` with `PS2SDK_BUILD_TESTS=OFF` and `PS2SDK_WARNINGS_AS_ERRORS=ON` (`-Wall -Wextra -Wpedantic -Werror`).
- Generated minimal cooked ISO, raw 2352-byte Mode 1 BIN, and raw 2352-byte Mode 2/Form 1 BIN fixtures. `ps2recomp extract` listed the disc entries from all three.
- Generated a minimal PS2 ELF32 BOOT2 fixture inside cooked ISO and raw BIN fixtures. `ps2recomp recompile` extracted BOOT2 and generated C++ from all tested layouts.
- CLI reports version 0.6.4.

## Not verified / remaining work

- GoogleTest suite was not run in this environment. Regression tests for cooked ISO and raw BIN extraction were added to `tests/unit/test_disc_bin.cpp` for CI/GoogleTest execution.
- Android APK/NDK build was not run in this environment.
- No actual commercial game ISO/BIN or extracted ELF was supplied, so the 9,727 unsupported-instruction report from the user's screenshot has not been remeasured against the original game.
- This patch does not complete COP2/VU0 macro instruction or full MMI coverage; unsupported operations remain explicitly reported.
- Vulkan GS GPU rendering remains outside this patch; the current staging backend is not a complete GS renderer.
