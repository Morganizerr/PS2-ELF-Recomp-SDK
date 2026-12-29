# PS2 ELF Recomp SDK

An open-source, clean-room **PlayStation 2 static recompilation SDK** written in **C++20** that analyzes PS2 ELF32 executables, translates supported MIPS R5900 instructions into native **ARM64** C++ code, integrates a reusable PS2 compatibility runtime, and targets **Android APK** projects with a **Vulkan** graphics backend.

> **Current Status: Milestone 1 (Foundation & ELF32 Analyzer)**  
> This is **not** a finished PS2 emulator or full recompiler yet. See [docs/milestones.md](docs/milestones.md) for verified progress and known limitations.

## Repository

`Morganization/PS2-ELF-Recomp-SDK`

## Technical Configuration

- **Execution Model**: Ahead-of-time static recompilation (no dynamic JIT as primary path)
- **Host Build**: Linux (Ubuntu), CMake 3.20+, Ninja, C++20
- **Target Platform**: Android 8.0+ (API 26), `arm64-v8a` (primary test target: Samsung Galaxy S9+ `SM-G965F` / Exynos 9810)
- **Graphics Backend (M6)**: Vulkan
- **Android Shell**: Kotlin + JNI + Gradle Wrapper
- **Testing**: GoogleTest (clean-room synthetic ELF32 fixtures; zero copyrighted game files)

## Build & Test (Linux)

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

### Run CLI

```bash
./build/linux-release/compiler/cli/ps2sdk --help
./build/linux-release/compiler/cli/ps2sdk inspect path/to/homebrew.elf
./build/linux-release/compiler/cli/ps2sdk analyze path/to/homebrew.elf --json
./build/linux-release/compiler/cli/ps2sdk validate path/to/homebrew.elf
./build/linux-release/compiler/cli/ps2sdk init --id SLUS-00000 --region USA --out ./my_game_profile.json
```

## Build (Android ARM64-v8a)

Requires JDK 17, Android SDK (API 34 / build-tools), and Android NDK (`ANDROID_NDK_HOME`).

```bash
cd android
gradle :app:assembleDebug
```

## Legal Notice

This repository contains **no** commercial PlayStation 2 game ISOs, proprietary executables, BIOS dumps, or copyrighted Sony assets. Users must supply their own legally obtained files.

## Documentation

- [Reference Analysis](docs/references.md)
- [Architecture](docs/architecture.md)
- [Milestones & Status](docs/milestones.md)
