# PS2 ELF Recomp SDK

An open-source, clean-room **PlayStation 2 static recompilation SDK** written in **C++20** that analyzes PS2 ELF32 executables, decodes MIPS R5900 instructions, emits native **C++20** code with a reference interpreter fallback, integrates reusable PS2 subsystem modules, and targets **Android ARM64 (`arm64-v8a`)** with **Vulkan**.

> **Current Release: v0.5.1**  
> Suitable for clean-room homebrew testing, R5900 static recompilation research, and Android ARM64 toolchain integration. Commercial PS2 games are **not** yet supported. See [docs/limitations.md](docs/limitations.md) and [docs/audit-v0.5.0.md](docs/audit-v0.5.0.md).

## Build & Test (Linux)

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

### CLI Usage (`ps2recomp` / `ps2sdk`)

```bash
./build/linux-release/compiler/cli/ps2recomp --version
./build/linux-release/compiler/cli/ps2recomp init --id HOMEBREW-0001 --region FREE --out game.toml
./build/linux-release/compiler/cli/ps2recomp inspect path/to/homebrew.elf
./build/linux-release/compiler/cli/ps2recomp analyze path/to/homebrew.elf --json
./build/linux-release/compiler/cli/ps2recomp validate path/to/homebrew.elf
./build/linux-release/compiler/cli/ps2recomp recompile path/to/homebrew.elf --out gen.cpp --report report.json
./build/linux-release/compiler/cli/ps2recomp benchmark
```

## Build (Android ARM64-v8a)

Requires JDK 17, Android SDK (API 34), and Android NDK `26.3.11579264`:

```bash
cd android
gradle :app:assembleDebug
```

## Documentation

- [v0.5.0 Audit](docs/audit-v0.5.0.md)
- [Architecture](docs/architecture.md)
- [Building](docs/building.md)
- [ELF Format](docs/elf-format.md)
- [Recompiler](docs/recompiler.md)
- [Runtime](docs/runtime.md)
- [Android Integration](docs/android.md)
- [Vulkan & GS](docs/vulkan.md)
- [Compatibility & Status](docs/compatibility.md)
- [Testing](docs/testing.md)
- [Limitations](docs/limitations.md)
- [Changelog](CHANGELOG.md)

## Legal Notice

This repository contains **no** commercial PlayStation 2 game ISOs, proprietary executables, BIOS dumps, or copyrighted Sony assets. Users must supply their own legally obtained files.
