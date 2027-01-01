# PS2-ELF-Recomp-SDK v0.9.31 — Runtime Audit

## Scope
Audited the supplied `PS2-ELF-Recomp-SDK-v0.9.30.zip` and cross-checked the separately supplied `PS2-ELF-Recomp-SDK-main.zip`. This update is based on the v0.9.30 tree because it contains the stated v0.9.30 runtime and Android preview implementation.

## What is present
- ISO9660 reader supports 2048-byte ISO and common raw BIN sector layouts, recursively lists files, reads `SYSTEM.CNF`, and extracts the `BOOT2` ELF.
- The Android analyzer recognizes ISO/BIN and exposes an `Extract BOOT2` action.
- Homebrew Lab loads an ELF32 PT_LOAD image into simulated 32 MiB EE RAM and executes supported R5900 instructions.
- DMAC hooks forward selected VIF1/GIF transfers to `GraphicsBridge`; the preview copies the runtime GS framebuffer into an Android bitmap.
- Initial EE syscall and SIF0 handling, plus a basic IOP RPC SID router, exist.

## Blocking gaps for retail-game preview
1. `IopRpcHle::HandleCall` currently fabricates successful replies for LOADFILE, IOPHEAP, CDVD and PADMAN. It does not parse each RPC's real request payload or load bytes/modules from the disc.
2. `Iso9660Extractor` is currently used by analysis/extraction JNI paths; it is not mounted into `HomebrewSession` and is not connected to the IOP RPC/CDVD/FILEIO guest-visible memory path.
3. FILEIO/CDVD calls are not fully implemented as real guest ABI operations (`open/read/seek/close`, CDVD command/status/search/read, completion/error semantics, IOP-side buffers and EE DMA transfers).
4. PADMAN, MCMAN and LIBSD are not complete IOP services. Returning a generic ready value is not a valid substitute for their structures, state machines and RPC contracts.
5. The current graphics bridge is a partial GIF/GS path. Retail rendering additionally needs correct DMA chain tags, VIF unpack/microprogram execution, VU1 behavior, GIF packet semantics, GS state/texture/CLUT/framebuffer behavior and synchronization.
6. The EE interpreter/recompiler does not yet provide complete retail R5900 + MMI + COP2/VU semantics. An unsupported instruction or incorrect exception/branch delay behavior can stop or corrupt execution before graphics.
7. SPU2 is not a complete retail audio implementation.

## Preview semantics
The Game Preview window displays the current `HomebrewSession` framebuffer. It does not boot an ISO itself. The demo ELF can exercise the synthetic GS path; an extracted retail BOOT2 ELF is not guaranteed to run correctly in this runtime. `Extract BOOT2` extracts an executable for analysis; it does not mean the full disc has been mounted or all game assets are available at runtime.

## Validation performed
- Configured host CMake with `PS2SDK_BUILD_TESTS=OFF` and `PS2SDK_BUILD_CLI=ON`.
- Built all configured host libraries and CLI targets successfully with the project's warning flags and warnings-as-errors.
- Android Gradle build, Android NDK build, device execution, and retail ISO rendering were not run here.

## Required next engineering milestone
Implement an IOP service layer with explicit ABI handlers and an attached disc image:
- Mount ISO/BIN for the lifetime of a session.
- Implement CDVD init/status/search/read and FILEIO open/read/lseek/close with real request parsing, bounds checks, correct result structures and guest memory transfers.
- Implement LOADFILE module loading from disc and IOP memory allocation rather than fabricated module IDs.
- Add deterministic tests for each service using synthetic ISO images and guest-memory request packets.
- Only then resume the retail boot trace and implement the specific PADMAN/MCMAN/LIBSD requests actually observed.

Do not describe v0.9.31 as a working retail PS2 emulator or claim that a game title screen is fixed. This release is an audited SDK/runtime baseline, not completion of those missing subsystems.
