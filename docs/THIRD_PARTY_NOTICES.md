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
