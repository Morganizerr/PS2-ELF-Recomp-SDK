# PS2-ELF-Recomp-SDK v0.19.6

Open-source PlayStation 2 ELF analysis and static recompilation SDK with an Android ARM64 developer application and Homebrew Lab. The SDK accepts ELF32, ISO9660 images and raw BIN images for inspection and recompilation workflows.

> **Legal notice:** this repository does not contain PS2 BIOS files, commercial game images, game executables or proprietary assets. Use legally obtained homebrew or personal backups.

## Project layout

- `compiler/`: ELF parsing, R5900 decoding, CFG analysis, IR and C++ recompilation.
- `runtime/`: EE runtime, VU foundations, CDVD/ISO9660 and hardware subsystem components.
- `android/`: Android Studio application, JNI bridge and native CMake integration.
- `tools/`: release and unsupported-instruction audit utilities.
- `tests/`: C++ and Android/export regression tests.
- `.github/workflows/`: host build, tests, release and Android ARM64 APK workflows.

## Android application build

The Android project is in `android/` and uses Gradle Kotlin DSL.

Requirements:
- JDK 17
- Android SDK Platform 35 and Build Tools 35.0.0
- Android NDK 26.3.11579264
- CMake 3.22.1
- Gradle 8.7

Build the debug APK from the repository root:

```bash
cd android
gradle :app:assembleDebug --no-daemon
```

The configured ABI is `arm64-v8a`. The APK output is:

`android/app/build/outputs/apk/debug/app-debug.apk`

The same build is available through GitHub Actions in `.github/workflows/android-build.yml`. A successful source configuration is not a substitute for a successful CI APK build or device test.

## Host CLI build

```bash
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPS2SDK_BUILD_CLI=ON \
  -DPS2SDK_BUILD_TESTS=OFF \
  -DPS2SDK_WARNINGS_AS_ERRORS=ON
cmake --build build -j1
```

CLI examples:

```bash
build/compiler/cli/ps2recomp --version
build/compiler/cli/ps2recomp inspect game.iso
build/compiler/cli/ps2recomp inspect game.bin
build/compiler/cli/ps2recomp dependencies game.iso --json --out dependencies.json
build/compiler/cli/ps2recomp recompile game.bin --out generated_game.cpp --report report.json
build/compiler/cli/ps2recomp project --id SLUS_000.00 --title "Homebrew" --out my_game_project
```

## Release consistency check

```bash
python3 tools/validate_sdk_release.py
python3 tests/android/version_export_regression.py
```

The release validator checks that CMake, CLI, JNI and Kotlin report the same version, that Gradle project files and the AppCompat theme exist, and that the Android native CMake bridge is present.

## Architecture and current limitations

The current pipeline is:

```text
ELF32 / ISO9660 / raw BIN
  -> CDVD ISO9660 extraction and SYSTEM.CNF BOOT2 resolution
  -> ELF analyzer and R5900 decoder
  -> CFG/function analysis
  -> typed IR and static C++ generation
  -> EE runtime helper layer and Android JNI application
```

This is an interpreter-backed C++ recompilation path: generated C++ still relies on EE semantic helpers. It is not yet a complete self-contained direct R5900-to-ARM64 translator or a fully compatible PS2 system emulator.

Subsystem status is tracked in `PORTING_STATUS.md`. In particular, IOP/IRX relocation and module loading, complete EE MMIO/interrupt/device integration, VU microprogram compatibility, full GS/Vulkan rendering and Android SPU2 audio remain incomplete or unverified. Homebrew Lab provides ELF inspection and controlled smoke-test paths; it does not establish retail-game compatibility.

## HMSTH baseline

The latest recorded HMSTH input is `SLUS_202.51` extracted from the user's BIN. The v0.19.2 measured recompilation baseline is 4,089 generated functions, 363,095 translated instructions, 4,905 unsupported occurrences and 2,199 statically reachable unsupported occurrences. Export readiness remains false. These counts are carried forward as a baseline, not represented as a new v0.19.6 recompilation measurement.

See `PORTING_STATUS.md`, `docs/native-port-export.md` and the release notes for detailed scope and verification boundaries.


## Android Vulkan requirement (v0.19.6)

The Android app minimum SDK is API 24 because the native Vulkan loader library is exposed to NDK applications from API 24. Android 10 (API 29), including the intended Galaxy S9+ target, meets this requirement. The native CMake project reports a clear error if configured below API 24.
