# Third-Party Notices

This project (`PS2-ELF-Recomp-SDK`) is licensed under the MIT License (see `LICENSE`).

## Referenced Projects

### PS2Recomp (`ran-j/ps2recomp`)
- Repository: https://github.com/ran-j/ps2recomp
- License: GNU General Public License v3.0 (GPL-3.0)
- Referenced areas (design and documented PS2 hardware ABI cross-checks for v0.9.2):
  - **EE Kernel SYSCALL numbering & SIF register syscall convention** (`0x76`–`0x7A`, `0x7F`, and negative interrupt-safe syscall IDs), cross-checked against `ps2xRuntime/src/lib/Kernel/Syscalls/Dispatcher.cpp` and implemented cleanly in `runtime/homelab/include/ps2sdk/homelab/ee_syscalls.hpp`.
  - **GS 4 MB swizzled VRAM addressing** (`PSMCT32`, `PSMCT16`/`16S`, `PSMZ16`/`16S`, `PSMT8`, `PSMT4` page/block/column tables from the PlayStation 2 GS specification), cross-checked against `ps2xRuntime/include/runtime/gs/ps2_gs_*.h` and implemented cleanly in `runtime/gs/include/ps2sdk/gs/gs_swizzled_vram.hpp`.
  - **SCE library symbol categories** (`crt0`, `libkernl`, `libgraph`, `libdma`, `libsif`, `libcdvd`, `libpad`, `libspu2`, `libipu`), summarized into a compact recognizer in `compiler/analysis/include/ps2sdk/analysis/sce_symbols.hpp`.

No GPL-3.0 desktop studio (`ps2xStudio/`), PS Vita runtime (`ps2_vita_runtime.cpp`), or raw symbol JSON dumps are included in `PS2-ELF-Recomp-SDK`.


## Reference Archives Audited in v0.11.0 (2027-01-01)

| Repository | License | Usage in `PS2-ELF-Recomp-SDK` |
|---|---|---|
| `iris` (`Allkern/Lisandro Alarcon`, commit `90dae6a`) | MIT License (`Copyright (c) 2025 Allkern/Lisandro Alarcon`) | Compatible with direct adaptation with attribution; used as reference for ISO9660/IOP/GS layout. |
| `PS2Recomp` (commit `d21b8ac`) | GNU GPL v3.0 | **Architectural/behavioral reference only** — no GPL source files copied into this MIT repository. |
| `PCSX2` (commit `2e19051`) | GNU GPL v3.0 (plus LGPL/MIT third-party deps) | **Hardware behavioral reference only** — no GPL source files copied into this MIT repository. |
| `ARMSX2` (`https://github.com/ARMSX2/ARMSX2`) | External URL only (archive not supplied offline) | Not inspected offline; referenced for future Android ARM64 roadmap items. |

All new code added in `v0.11.0` (`irx_loader.hpp`, `disc_session.hpp`, `test_v011_integration.cpp`) is clean-room C++20 authored under the repository's MIT License.

## Additional Reference Archives Audited for v0.12.0 (2027-01-02)

The following user-supplied source archives were inspected to identify architecture, runtime boundaries, Android build patterns, and licensing. **No source code from these archives was copied into the SDK or the embedded Android export template in v0.12.0.** The exported template bundles only files already present in this MIT-licensed SDK, plus original project-template files.

| Supplied archive / project | License observed in supplied archive | Audit result and use | Code copied? |
|---|---|---|---|
| `PS2Recomp-main.zip` (`ran-j/PS2Recomp`) | GPL-3.0 | Static recompilation architecture, function emission, EE/IOP split, game profiles, and analysis/report patterns reviewed. Useful as a conceptual design reference; desktop runtime has separate dependencies and incomplete hardware areas. | No |
| `HMAWL-PS2Recomp-main.zip` (`PotatoRecomp/HMAWL-PS2Recomp`) | GPL-3.0 | Android/Gradle and per-game project structure reviewed. This targets **Harvest Moon: A Wonderful Life Special Edition**, not **Save the Homeland**. Its game-specific addresses, hooks, patches, and configuration are not applicable to HMSTH. | No |
| `UltramanNexus-PS2Recomp-main.zip` | No root license file was identified in the supplied archive | Android project layout and project-specific integration reviewed as examples only. Because redistribution permissions were not established from the supplied archive, no source was copied. | No |
| `pcsx2-master.zip` (`PCSX2`) | GPL-3.0 (`COPYING.GPLv3`) | EE/R5900, VU, IOP, DMA/VIF/GIF, GS, IPU, CDVD, and SPU2 behavior reviewed as a hardware-accuracy reference. It is a large dynamic emulator codebase, not a drop-in static AOT runtime. | No |
| `ARMSX2-master.zip` (`ARMSX2`) | GPL-3.0 (`COPYING.GPLv3`) | ARM64-specific JIT/assembly and CPU/runtime adaptations reviewed as reference material. This is a PCSX2-derived emulator fork, not a ready-made static recompilation backend. | No |
| `ghidra-master.zip` (`NationalSecurityAgency/ghidra`) | Apache License 2.0 (`LICENSE`) | MIPS ELF loading, disassembly, relocation, control-flow, and function discovery reviewed as an external reverse-engineering workflow. Ghidra is not embedded in the Android runtime. | No |

### Licensing and clean-room boundary

- This SDK remains under its existing MIT license. The v0.12.0 native-port export template includes the SDK's own `LICENSE` text as `PS2SDK-LICENSE-MIT.txt`.
- GPL-3.0 projects were used only for architecture/behavior study. No GPL source files or generated derivative source were copied into this SDK release. If GPL implementation code is imported in a future release, the project must first make and document an explicit licensing decision and satisfy all applicable GPL obligations.
- The Ghidra Apache-2.0 license does not automatically make its code appropriate for embedding; no Ghidra source or binary is included.
- The Ultraman archive's supplied files did not establish a license suitable for redistribution; its code is not included.
- No BIOS, commercial game executable, ISO/BIN, proprietary SDK, or commercial game assets are included.
