# Audit & Source Integration Report — v0.11.0

## 1. Audited Archives & License Compliance

| Archive | Commit | License | Policy in This MIT SDK |
|---|---|---|---|
| `PS2-ELF-Recomp-SDK-main.zip` | `6f7df88` (`v0.10.1`, `versionCode = 62`) | **MIT** (`Copyright (c) 2026 Morganization`) | Primary codebase (retained & extended) |
| `iris-master.zip` | `90dae6a` | **MIT** (`Copyright (c) 2025 Allkern/Lisandro Alarcon`) | Compatible with direct adaptation + attribution |
| `PS2Recomp-main.zip` | `d21b8ac` | **GPL-3.0** | **Behavioral/architectural reference only** — zero code copied |
| `pcsx2-master.zip` | `2e19051` | **GPL-3.0** (plus LGPL/MIT 3rdparty) | **Hardware behavioral reference only** — zero code copied |
| `ARMSX2` (`https://github.com/ARMSX2/ARMSX2`) | N/A | **Not attached offline** | External URL reference only; archive not inspected |

> Because `PS2-ELF-Recomp-SDK` is licensed under **MIT**, no GPL-3.0 source files from `PS2Recomp` or `PCSX2` were copied directly. All new modules in `v0.11.0` are clean-room C++20 implementations verified with `-Wall -Wextra -Wpedantic -Werror`.

## 2. Module Mapping Table

| Modul | Source Referensi | Implementasi SDK (`v0.11.0`) | Tindakan | Status |
|---|---|---|---|---|
| EE / R5900 | `PS2Recomp` (`ps2xRecomp`), `PCSX2` (`pcsx2/`) | `compiler/mips/`, `compiler/recompiler/`, `runtime/ee/` | Pertahankan pipeline AOT + fallback interpreter; tambah test regresi | Partial (native ARM64 backend masih roadmap) |
| IOP / R3000 | `PCSX2`, `Iris` (`src/iop/`) | `runtime/iop/include/ps2sdk/iop/iop_runtime.hpp` | Pertahankan hardening `TranslateRamAddress` & delay slot `v0.10.1` | Partial (scheduler IOP penuh belum) |
| **IRX Loader** | `PS2SDK` ELF32 MIPS ABI, `PCSX2` behavior | **`runtime/iop/include/ps2sdk/iop/irx_loader.hpp`** *(BARU)* | Implementasi nyata `ET_REL` / `0xFF80` / `0xFF81`, `.iopmod`, relokasi `R_MIPS_32`, `R_MIPS_26`, `R_MIPS_HI16`/`LO16` | **Implemented & Tested (host C++20)** |
| SIF / RPC | `PCSX2`, `PS2SDK` | `runtime/sif/`, `runtime/homelab/.../iop_rpc_hle.hpp` | Pertahankan router `BIND_RPC` / `CALL_RPC` & `SIF0` `DMAC ch=5` IRQ | Partial (`LOADFILE` & `CDVD` nyata masih bertahap) |
| **CDVD / ISO9660** | `Iris` (`src/ps2_iso9660.c`), `PCSX2` (`CDVD/`) | `runtime/cdvd/`, **`runtime/homelab/.../disc_session.hpp`** *(BARU)* | Sesi disc persisten setelah ekstraksi `BOOT2` + normalisasi path PS2 (`cdrom0:\...;1`) | **Implemented & Tested (host C++20)** |
| VU0 / VU1 | `PCSX2` | `runtime/vu0/`, `runtime/vu1/`, `runtime/vif/` | Pertahankan modul existing | Partial |
| GS / GIF | `PCSX2`, `Iris` (`src/gs/`) | `runtime/gif/`, `runtime/gs/` | Pertahankan `GraphicsBridge` & swizzled VRAM | Partial (Vulkan pipeline penuh belum) |
| SPU2 Audio | `PCSX2` | `runtime/spu2/` | Pertahankan modul existing | Partial (output audio NDK/Oboe belum) |
| Android ARM64 | `ARMSX2` (URL saja; ZIP tidak dilampirkan) | `android/app/`, `android/native/` | Pertahankan Gradle/NDK/JNI/Vulkan IDE & Homebrew Lab | Verified di GitHub Actions CI |

## 3. What Was Completed in `v0.11.0`

- **Clean-room IOP/IRX `ET_REL` ELF32 loader** (`runtime/iop/include/ps2sdk/iop/irx_loader.hpp`):
  - Accepts `ET_REL` (`1`), `0xFF80`, and `0xFF81` little-endian MIPS ELF32.
  - Maps `SHF_ALLOC` sections sequentially with power-of-two alignment inside the 2 MiB IOP RAM.
  - Zero-fills `SHT_NOBITS` (`.bss`).
  - Parses `SHT_IOPMOD` (`0x70000080`) for `moduleinfo`, `entry`, `gp_value`, `text`/`data`/`bss` sizes, `version`, and module name.
  - Applies verified MIPS relocations: `R_MIPS_32`, `R_MIPS_26`, and paired `R_MIPS_HI16`/`R_MIPS_LO16` with signed-carry handling.
  - Rejects invalid magic, out-of-bounds sections, unpaired `HI16`, unaligned targets, and unsupported relocation types with explicit error messages.
- **Persistent ISO9660 `DiscSession`** (`runtime/homelab/include/ps2sdk/homelab/disc_session.hpp`):
  - Keeps ISO/BIN disc handle metadata open after `BOOT2` extraction.
  - Normalizes PS2 disc paths (`cdrom0:\MODULES\SIO2MAN.IRX;1` -> `MODULES/SIO2MAN.IRX`, case-insensitive lookup).
  - Never fabricates successful reads when no disc is open or a file is missing.
- **Integration test suite** (`tests/integration/test_v011_integration.cpp`):
  - Synthetic IRX `ET_REL` relocation test (`R_MIPS_32`, `R_MIPS_26`, `R_MIPS_HI16`/`LO16`, `.iopmod`).
  - Error-path tests (bad magic, invalid relocation type, unpaired `HI16`, out-of-RAM).
  - `DiscSession` path normalization and closed-disc safety tests.
  - `EeSyscallDispatcher` + `IopRpcHle` regression checks.

## 4. Still Required (Truthful Remaining Work)

- **Native ARM64 backend**: direct AArch64 code emission, register allocation, block cache & linking (currently generates C++20 calling EE runtime helpers).
- **IRX symbol import/export linking & execution**: resolving `irx_imports`/`irx_exports` tables across multiple modules and executing module `start`/`stop` entry points on IOP.
- **Full `CDVD` / `FILEIO` / `LOADFILE` streaming**: wiring `DiscSession` + `IrxLoader` directly into `sceCdSearchFile` / `sceCdRead` / `fioRead` / `SifLoadModule` inside the live runtime loop.
- **Complete GS/VU/SPU2 hardware pipeline & Android audio output**.
- **Standalone per-game Android project export** that compiles and links natively without scaffolding gaps.

## 5. Build & Verification Instructions

### Local Host C++20 Integration Test
```bash
INCS=$(find . -type d -name include | sed 's/^/-I/' | tr '\n' ' ')
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror $INCS \
  tests/integration/test_v011_integration.cpp \
  runtime/cdvd/src/iso9660_extractor.cpp \
  runtime/ee/src/ee_runtime.cpp \
  compiler/mips/src/r5900_decoder.cpp \
  runtime/common/src/logger.cpp \
  -o /tmp/test_v011_integration && /tmp/test_v011_integration
```

### Termux Push to GitHub Actions (Builds Android ARM64 APK)
```bash
cd ~/PS2-ELF-Recomp-SDK
rm -rf PS2-ELF-Recomp-SDK
rm -rf ~/ps2sdk_tmp && mkdir -p ~/ps2sdk_tmp
unzip -oq ~/storage/downloads/PS2-ELF-Recomp-SDK-Integrated.zip -d ~/ps2sdk_tmp
cp -rf ~/ps2sdk_tmp/PS2-ELF-Recomp-SDK/. .
grep -n "versionName" android/app/build.gradle.kts
git add -A
git commit -m "v0.11.0: integrate clean-room IRX ET_REL loader, DiscSession, and audit"
git push origin main
```
