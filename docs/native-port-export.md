# Android Native Port ZIP Export

## Purpose

The Android app's **Export Android Native Port (.zip)** action converts the currently selected PS2 ELF analysis/recompiler output into a separate Android Gradle + Android NDK/CMake source project. The ZIP is intended to be pushed to a separate GitHub repository and built there.

## Input handling

- Standalone ELF: used directly by the current native analyzer/recompiler.
- ISO/BIN: the app calls the SDK's ISO9660 BOOT2 extractor first, then analyzes and recompiles the extracted BOOT2 executable.
- Empty selection/demo path: export is rejected if the recompiler returns no `region_*` functions; a placeholder/demo export must not be mistaken for game output.

## Export contents

- Android Gradle project and manifest.
- CMake project configured for `arm64-v8a` Android builds and a host smoke-build mode.
- GitHub Actions workflow that attempts to build and upload a debug APK.
- SDK-owned runtime/compiler subset (MIT): common utilities, EE runtime, VU0/VU1 runtime subset, CDVD ISO extractor, MIPS decoder, required ELF header support, and supporting public headers.
- C++ files containing the generated region functions, one function per translation unit.
- `game.toml`, generated function declarations, game metadata header, unsupported/trap report, `project.json`, README and `PORTING_STATUS.md`.

## Workflow

1. Select an owned PS2 ELF, ISO or BIN in the SDK app.
2. Choose **Export Android Native Port (.zip)**.
3. Choose a destination for the ZIP in Android's document picker.
4. Extract the archive into a new GitHub repository root.
5. Push the project. The included workflow runs `gradle :app:assembleDebug` and uploads the resulting APK artifact if the Android toolchain build succeeds.
6. Inspect `PORTING_STATUS.md` and `reports/traps_report.txt`; resolve unsupported instructions and runtime dependencies before attempting real game boot.

## Current limitations

The ZIP is a self-contained Android build scaffold around the current SDK-generated C++ and bundled SDK runtime subset. It does not mean the game is playable. The current code generator still emits calls to `EeRuntime` semantic helpers; the full native instruction backend and runtime behavior are incomplete. The current runtime only covers subsets of the EE/IOP/VU/CDVD/GS/SPU2 architecture. In particular, complete IOP/IRX and LOADFILE, disc asset loading, VU microprogram execution, GS/Vulkan game rendering, SPU2 Android output, guest function dispatch, and the Android game loop remain incomplete or unverified.

The ZIP intentionally omits the original ELF, ISO/BIN, BIOS and game assets. Add only assets lawfully extracted from a disc you own, and implement the game-specific loader/runtime path. HMAWL (A Wonderful Life Special Edition) hooks and offsets do not apply to HMSTH (Save the Homeland).
