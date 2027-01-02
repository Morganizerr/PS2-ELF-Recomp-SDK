# Android Native Port ZIP Export

## Purpose

The Android app's **Export Android Native Port (.zip)** action converts the currently selected PS2 ELF analysis/recompiler output into a separate Android Gradle + Android NDK/CMake source project. The ZIP is intended to be pushed to a separate GitHub repository and built there.

## Input handling

- Standalone ELF: used directly by the current native analyzer/recompiler.
- ISO/BIN: the app calls the SDK's ISO9660 BOOT2 extractor first, then analyzes and recompiles the extracted BOOT2 executable.
- Empty selection/demo path: export is rejected if the recompiler returns no callable guest functions or no generated dispatch registrations.

## Export contents

- Android Gradle project and manifest.
- CMake project configured for `arm64-v8a` Android builds and a host smoke-build mode.
- GitHub Actions workflow that attempts to build and upload a debug APK.
- SDK-owned runtime/compiler subset (MIT): common utilities, EE runtime, VU0/VU1 runtime subset, CDVD ISO extractor, MIPS decoder, required ELF header support, and supporting public headers.
- C++ files containing the generated guest functions, one function per translation unit.
- `generated/registry.cpp`, which registers every generated guest entry point with `EeRuntime::RegisterFunction`.
- `game.toml`, generated function declarations, game metadata header, unsupported/trap report, `project.json`, README and `PORTING_STATUS.md`.
- Standalone BOOT ELF and direct ISO/raw BIN document pickers; the disc path reads SYSTEM.CNF, resolves/extracts BOOT2, loads PT_LOAD segments (including BSS zero-fill), and offers a one-shot entry-point dispatch smoke action.

## Workflow

1. Select an owned PS2 ELF, ISO or BIN in the SDK app.
2. Choose **Export Android Native Port (.zip)**.
3. Choose a destination for the ZIP in Android's document picker.
4. Extract the archive into a new GitHub repository root.
5. Push the project. The included workflow runs `gradle :app:assembleDebug` and uploads the resulting APK artifact if the Android toolchain build succeeds.
6. Inspect `PORTING_STATUS.md` and `reports/traps_report.txt`; resolve unsupported instructions and runtime dependencies before attempting real game boot.

## Current limitations

The ZIP is a self-contained Android build scaffold around the current SDK-generated C++ and bundled SDK runtime subset. It does not mean the game is playable. The current code generator still emits calls to `EeRuntime` semantic helpers; the full native instruction backend and runtime behavior are incomplete. The current runtime only covers subsets of the EE/IOP/VU/CDVD/GS/SPU2 architecture. Generated guest functions are now registered with the EE dispatcher, and standalone BOOT ELF PT_LOAD segments can be loaded into EE memory. However, the direct ISO/raw BIN path only extracts and loads BOOT2; it is not CDVD command emulation or a full BIOS boot. CUE parsing, complete IOP/IRX and LOADFILE, runtime disc asset access, VU microprogram execution, GS/Vulkan game rendering, SPU2 Android output, and a persistent Android game loop remain incomplete or unverified.

The ZIP intentionally omits the original ELF, ISO/BIN, BIOS and game assets. Add only assets lawfully extracted from a disc you own, and implement the game-specific loader/runtime path. HMAWL (A Wonderful Life Special Edition) hooks and offsets do not apply to HMSTH (Save the Homeland).


## v0.16.9 CLI input path

The CLI project generator accepts `--input <ELF|ISO|BIN>` and extracts the BOOT2 executable from a supported ISO/BIN before recompilation. `--elf` remains a compatibility alias. The generated project is still a porting scaffold when unsupported instructions remain; use the recompile JSON report and `--require-complete` gate before declaring the generated C++ ready.


## v0.17.0 function-level output

The recompiler emits a separate C++ function for each function candidate discovered by `FunctionAnalyzer`. `generated_function_count` is the authoritative field; legacy `generated_region_count` and `generated_region_wrappers` remain for compatibility. Function emission completion only means all discovered candidates have a generated body. It does not mean every instruction is supported or the output is ready for porting.


## v0.19.1 generated dispatch and ELF loading

The recompiler emits `RegisterGeneratedFunctions(EeRuntime&)`, and the Android ZIP exporter extracts the registrations into `generated/registry.cpp`. The generated app initializes the EE runtime, registers guest functions, lets the user select the matching standalone BOOT ELF, loads PT_LOAD bytes and BSS, and offers a one-shot entry-point dispatch smoke action. This validates the path from generated C++ to runtime dispatch and ELF memory initialization, but it is not a frame scheduler or proof of retail-game boot.


## v0.19.2 direct disc-to-BOOT2 loading

The generated app now accepts a supported cooked ISO or raw BIN directly. Native code uses `Iso9660Extractor` to parse `SYSTEM.CNF`, resolve the `BOOT2` path, extract that ELF, validate it with `ElfAnalyzer`, and load its PT_LOAD segments through `LoadElfImage`. The reusable `LoadBootElfFromDisc` helper exposes this flow outside JNI. CUE files are not parsed; select the BIN directly. The Run action remains a one-shot generated entry dispatch smoke test, not a continuous EE/IOP system.
