# PS2-ELF-Recomp-SDK v0.19.10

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

The current HMSTH measurement for v0.19.9 is 4,089 generated functions, 363,519 translated instructions, 4,481 unsupported occurrences and 2,037 statically reachable unsupported occurrences. Export readiness remains false.

See `PORTING_STATUS.md`, `docs/native-port-export.md` and the release notes for detailed scope and verification boundaries.


## Android Vulkan requirement (introduced in v0.19.8)

The Android app minimum SDK is API 24 because the native Vulkan loader library is exposed to NDK applications from API 24. Android 10 (API 29), including the intended Galaxy S9+ target, meets this requirement. The native CMake project reports a clear error if configured below API 24.


## v0.19.9 R5900 coverage update

The compiler now decodes and lowers DMULT, DMULTU, DDIV and DDIVU, with matching EE runtime/interpreter operations. The current HMSTH measurement is 4,481 unsupported occurrences, including 2,037 statically reachable candidates. The export remains not ready for porting.


## v0.19.10 HMSTH update

The current HMSTH BOOT2 recompilation emits 4,087 functions and translates 299,465 instructions with zero unsupported instructions in emitted code. Two post-return data candidates are explicitly excluded and documented in `artifacts/hmsth-slus-20251/SLUS_202.51_report.json`. Host SDK/native project builds and finite native smoke tests pass; Android APK and gameplay are not yet verified.


## v0.19.13 EE execution session

The EE runtime now exposes `EeExecutionSession`, a small integration layer that loads a validated ELF image and runs bounded interpreter slices across frames. This is an execution harness, not a complete PS2 boot implementation. IOP/IRX, SIF/DMAC, VIF/GIF/GS, VU, CDVD protocol and SPU2 integration remain incomplete; retail-game boot and gameplay are not verified.


## v0.19.14 HMSTH Android scheduler integration

The native Android template now includes the persistent EE scheduler. After loading a BOOT ELF or PS2 ISO/BIN, the test UI can execute one bounded EE interpreter slice at a time. PC and pending branch-delay state persist between slices. This is an execution/debugging milestone, not a playable PS2 emulator: IOP/IRX/SIF, full CDVD services, DMAC/VIF/GIF/GS, VU microprograms, SPU2, and Vulkan rendering remain incomplete.


## v0.19.19 IOP/IRX loader hardening

IRX loading is transactional: failed validation or relocation no longer leaves partially written IOP RAM. Relocation entry sizing and symbol-table bounds are validated, and duplicate module names are rejected. A standalone regression harness is provided under `tests/manual/`. This does not yet provide full IRX module execution or retail-game compatibility.


### v0.19.20 IOP build integration

The vendored `ps2xIOP` static library is now part of the top-level CMake build and is linked transitively by `ps2sdk_ee`. This validates compilation and link availability only; the EE/IOP host adapter and retail HMSTH boot path remain integration work.
