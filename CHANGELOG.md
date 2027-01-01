## [0.16.5] - 2027-01-02

### Homebrew Lab / IOP diagnostics
- Added explicit LOADFILE request/success/failure counters and last requested module path/error to Homebrew Lab telemetry.
- Added ISO directory-entry count and last successfully read disc path to runtime status.
- Tightened LOADFILE path payload validation: invalid control/non-ASCII bytes reject the candidate instead of being silently removed and concatenated.
- Made PS2 `cdrom:` / `cdrom0:` device-prefix normalization case-insensitive, including mixed-case game requests.
- Updated Game Preview telemetry selection and synchronized SDK version metadata to 0.16.5.

### Validation
- Host CMake core build (tests disabled) passed with warnings-as-errors.
- HomebrewSession header syntax check passed with warnings-as-errors.
- Android APK build and device runtime validation have not been performed in this environment.

## [0.16.4] - 2027-01-02

### Fixed
- Rebuilt the embedded Android native-port template from the current SDK-owned runtime/compiler source tree. Previously, the embedded EE runtime and R5900 decoder were stale compared with the active SDK sources, so exported game projects could omit later fixes.
- Added an export-template consistency check and a host CMake smoke test that compiles and runs a synthetic generated region against the exact runtime sources shipped in the export template.
- Replaced the generated-port template's incorrect MIT license notice with the SDK GPL-3.0 license file.

### Verification boundary
- Host core and generated-project smoke builds are tested separately.
- Android NDK/APK build and retail-game compatibility still require GitHub Actions and device testing.
## [0.16.3] - 2027-01-02

### Added
- Added an automated VU1 PATH1 integration regression that uploads a GIF packet into VU1 data memory, triggers XGKICK, and verifies the callback reaches GIF decoding and GS framebuffer rasterization.
- Added a VIF1 MPG + MSCAL integration regression that uploads and executes a VU1 microprogram and verifies the resulting vector register state.
- Synchronized active SDK, JNI, Android, CLI, recompiler, Homebrew Lab, and export metadata to 0.16.3 (Android versionCode 85).

### Validation
- Standalone C++20 integration smoke test built with `-Wall -Wextra -Wpedantic -Werror`: PASS.
- VU1 XGKICK -> GIF -> GS framebuffer pixel check: PASS.
- VIF1 MPG -> VU1 MSCAL -> VADD register result check: PASS.
- Android NDK/APK build and device execution: NOT RUN.

### Scope boundary
- This is integration coverage for the tested VU1/GIF paths, not a claim of complete VU1 ISA, VIF1, GS, or Vulkan hardware compatibility.

## [0.16.2] - 2027-01-02

### R5900 MMI pipeline transfer integration
- Added PMFHL modes LW/UW/SLW/LH/SH and PMTHL.LW decoding.
- Implemented HI/LO and HI1/LO1 pipeline transfer semantics in the EE interpreter.
- Routed static C++ output through the EE interpreter fallback for these operations.
- Added decoder, runtime-state, and static-lowering regression coverage.
- Synchronized Android/JNI/Kotlin/CLI/export version metadata; Android versionCode is 84.
- Host Release core build with GCC 14.2 and `-Werror` passed. Android NDK/APK validation remains pending.

## [0.16.1] - 2027-01-02

### R5900 decoder and semantic integration
- Added explicit R5900 MFSA/MTSA decode identities for SPECIAL funct 0x28/0x29.
- Connected MFSA/MTSA lowering to the existing EE SA register runtime accessors (`GetSa`/`SetSa`).
- Added decoder/disassembly regression coverage for both instructions.
- Bumped SDK/app version to 0.16.1 (Android versionCode 82).

### Integration boundary
- This release does not claim full PCSX2/ARMSX2/PS2Recomp runtime integration. Upstream files remain separately licensed and are only active where an SDK adapter/build target invokes them. Remaining VU, IOP, GS, DMA and audio integration requires dedicated semantic adapters and tests.

## [0.15.9] - 2027-01-02

## [0.15.9] - 2027-01-02

### Fixed
- Fixed the Android JNI SDK version endpoint, which incorrectly returned `0.14.3` while the app, CLI, and native log reported `0.15.8`.
- Synchronized the SDK version strings to `0.15.9` and incremented Android `versionCode` to `81`.
- Kept the ZIP export namespace regex escaped as a literal closing brace; added a source-level regression check for the exact Kotlin regex.

### Validation
- Host Release build and CLI version check are required before release.
- Android APK build and on-device export validation are delegated to GitHub Actions/device testing.


- Fixed Android CI NDK path setup by resolving the NDK from `ANDROID_HOME` at build time.
- Added a Termux host-build script and step-by-step GitHub Actions / APK handoff instructions.
- Synchronized app, JNI, Kotlin, and CMake version strings to 0.15.9.
- No claim of complete PS2 retail-game compatibility; see `docs/implementation-status.md`.

## [0.15.7] - 2027-01-02

### Android build integration and version synchronization
- Android native CMake now consumes the canonical SDK CMake targets instead of maintaining a duplicate, partial source list.
- Synchronized CMake, Android Gradle, JNI, and Kotlin version strings to 0.15.7; Android versionCode is 79.
- Kept the existing 81 host regression tests and documented that Android NDK/APK and retail HMSTH gameplay still require device/toolchain validation.

## [0.15.6] - 2027-01-02

### Added
- EE interpreter semantics for PMADDW and PMSUBW, including the PCSX2-modeled R5900 multiply accumulator correction and two independent word pipelines.
- EE interpreter semantics for PMADDH, PMSUBH, PMULTH, PHMADH, PHMSBH, and PDIVBW.
- Regression coverage for the extended MMI multiply/accumulate/divide operations.

### Validation
- Host Release build with GCC 14.2, C++20, and warnings-as-errors passed.
- Standalone MMI runtime regression covering PMADDW, PMSUBW, PMADDH, PHMADH, PMULTH, PMSUBH, PHMSBH, and PDIVBW passed.
- GoogleTest suite was not executed in this environment; its upstream dependency target was unavailable locally.

### Limitations
- This release does not claim complete R5900/MMI, COP0/COP2, VU microprogram, GS, IOP, or SPU2 compatibility.
- MMI operations currently use interpreter semantics; native ARM64 lowering remains separate work.


### MMI multiply/divide interpreter integration
- Added EE interpreter execution for PMULTW and PMULTUW, including independent pipeline-0 and pipeline-1 HI/LO state and 128-bit destination results.
- Added EE interpreter execution for PDIVW and PDIVUW, including divide-by-zero and signed INT32_MIN / -1 handling.
- Added a standalone regression harness covering decoder recognition, signed parallel multiplication, and signed parallel division.
- Bumped SDK version to 0.15.3 and Android versionCode to 75.

### Validation boundaries
- GCC 14.2 C++20 Release build with warnings as errors: PASS.
- Standalone MMI multiply/divide regression harness: PASS.
- Full GoogleTest suite: NOT RUN (GoogleTest dependency unavailable in the offline environment).
- Android APK and HMSTH retail-game export/gameplay: NOT VERIFIED.
- PMADDW/PMSUBW and remaining MMI multiply-accumulate/halfword operations still require implementation and differential validation.

## [0.15.2] - 2027-01-02

### MMI semantic integration
- Added EE interpreter semantics for PABSW, PABSH, PADSBH, PSLLVW, PSRLVW, PSRAVW, PLZCW, PEXEH, PREVH, PEXEW, PROT3W, PINTEH, PINTH, PEXT5, PPAC5, PMFHI, PMFLO, PMTHI, PMTLO, PEXCH and PEXCW.
- Added static-recompiler fallback emission through `EeRuntime::StepInterpreter` for those newly implemented operations, preventing recognized instructions from being emitted as unsupported traps.
- Added regression tests for PABSW signed-min clamping, PADSBH lane behavior, PEXT5/PPAC5 round-trip and emitted interpreter fallback.
- Bumped SDK version to 0.15.2 and Android versionCode to 74.

### Validation boundaries
- Linux Release host build: PASS.
- Standalone MMI runtime regression harness: PASS.
- GoogleTest source added but full GoogleTest suite not executed in this environment.
- Android APK build and retail-game gameplay: NOT VERIFIED.
- Other decoded MMI operations (including multiply/accumulate and MMI HI/LO transfer variants) still require semantic implementation and tests.

## [0.14.2] - 2027-01-02

### Fixed
- Fixed Android native-port ZIP export failing during generated C++ region extraction. The namespace terminator regex now escapes the closing brace for Java/Kotlin regex syntax.
- Added a regression check covering region discovery, namespace terminator matching, and extraction of the final region body.
- Synchronized SDK, Android app, JNI, CLI, generated metadata, and CMake version to 0.14.2; Android versionCode advanced to 72.

### Verification boundaries
- Kotlin/JVM export-regex regression: PASS.
- Host C++ Release build: pending verification in this environment.
- Android APK build and end-to-end SAF ZIP export on device: NOT VERIFIED.
- Retail-game boot/gameplay: NOT VERIFIED.

## [0.14.1] - 2027-01-02

### Fixed
- Corrected CFG call edges: direct and indirect calls now retain the caller's return-continuation edge at `PC + 8` after the delay slot, while preserving the known direct callee edge where available.
- Avoids incorrectly modelling call blocks as terminal transfers, improving function-level CFG and downstream control-flow inspection.

### Added
- Regression coverage for a direct JAL call block, its delay slot, the callee edge, and the caller continuation edge.

### Verification boundaries
- Linux C++20 Release build with warnings-as-errors: PASS (tests disabled because GoogleTest was unavailable in this environment).
- GoogleTest regression suite: source added, NOT RUN locally.
- Android APK/NDK and retail-game boot/gameplay: NOT VERIFIED.

## [0.14.0] - 2027-01-02

### Fixed
- Corrected pseudo-direct J/JAL target region selection to use the architectural `PC + 4` high region, including 256 MiB boundary crossings.
- Replaced signed left-shift branch displacement arithmetic with defined signed multiplication to avoid undefined behavior for negative branch offsets.
- Tightened ERET recognition in CFG reachability to the exact architectural encoding (`0x42000018`) rather than matching any COP0 word with function field `0x18`.
- Synchronized SDK, Android app, JNI, CLI, generated project metadata, and CMake version to 0.14.0; Android versionCode advanced to 70.

### Added
- Regression tests for negative branch displacement, J/JAL region-boundary target calculation, and exact ERET recognition.

### Verification boundaries
- Linux C++20 Release build with warnings-as-errors: PASS.
- GoogleTest suite: NOT RUN locally (GoogleTest unavailable; FetchContent configuration did not complete).
- Android APK/NDK build and retail-game gameplay: NOT VERIFIED.
- This release does not claim complete R5900/VU instruction coverage or direct self-contained ARM64 code generation.

## [0.13.0] - 2027-01-02

### Added
- Extended non-destructive CFG reachability telemetry with delay-slot marking, unresolved indirect JALR calls, unresolved indirect JR/ERET transfers, and control-flow targets outside mapped executable regions.
- The unsupported-instruction report now exposes these CFG uncertainty counters so `0 reachable traps` is not mistaken for complete control-flow coverage.
- Added regression tests for JALR return continuation, delay-slot reachability, and unresolved indirect JR handling.

### Fixed
- Reachability now explicitly records unresolved indirect control transfers instead of silently treating their dynamic targets as known.
- Updated SDK, Android app, JNI, CLI, generated project metadata, and CMake version to 0.13.0.

### Verification boundaries
- Host Linux C++20 Release build with warnings-as-errors: PASS (24 build steps).
- Android Gradle/NDK APK build and retail HMSTH gameplay: not verified.
- CFG remains conservative and cannot resolve arbitrary function pointers or prove that every function/data boundary is correct.

## [0.12.0] - 2027-01-02

### Added
- Added **Export Android Native Port (.zip)** to the Android app.
- ISO/BIN input is routed through BOOT2 extraction before C++ export.
- Added an embedded, self-contained Gradle/Android NDK/CMake template with the SDK-owned runtime/compiler subset.
- Generated region functions are split into separate C++ translation units and accompanied by game metadata, unsupported-instruction report, project status, README, and a GitHub Actions APK workflow.
- Added reference-source audit and explicit third-party licensing notes.

### Fixed
- Added the ELF ISO extractor header dependency to the exported project template.
- Corrected static project generator version metadata to 0.12.0.

### Verification boundaries
- Host SDK Release build with tests disabled: PASS.
- Export template host CMake smoke-build using a synthetic region: PASS.
- Android Gradle/NDK build, GoogleTest suite, and retail-game gameplay: NOT VERIFIED in this environment.
- The generated archive is a buildable native Android project scaffold, not a claim that a retail PS2 game is already playable.

## [0.11.4] - 2027-01-01
### Added
- Added `Hotspot Args:` safe 24-byte ASCII peek for `a0`/`a1` and `a2` register display in `Hotspot Regs` to diagnose string/memory comparison loops (such as `0x116724` called from `0x109478`).
- Expanded `Current PC Window` from 6 to 16 instructions for clearer enclosing loop inspection.
- Added `"Hotspot Args:"` to `MainActivity.kt` compact HUD filter.

## [0.11.3] - 2027-01-01
### Fixed
- `IopRpcHle::HandleCall` now handles `LOADFILE (0x80000006)` `fno=0xFF` as an init/sync/status handshake (does not scan for a module path, writes `0`, signals `cli+0x08` semaphore, and does not fabricate a module ID).
- `EeSyscallDispatcher` `sceSifSetDma` (`0x77`) now inspects multi-transfer (`len >= 2`) descriptor arrays to forward `sdd[0]` as `ext_send_buf`/`ext_send_size` when `sdd[1]` contains the `SifRpcCallPkt`.
- Added unit/integration coverage in `tests/integration/test_v011_integration.cpp` for `LOADFILE fno=0xFF` and `len=2` `SifSetDma`.

## [0.11.2] - 2027-01-01
### Added
- Connected the full ISO/BIN disc session chain from Android UI/JNI (`MainActivity.kt` -> `nativeExtractBootElf` & `nativeHomebrewOpenDisc`) down to `HomebrewSession::OpenDiscSession(...)` and `LoadElfOrDiscFromFile(...)`.
- Added `"Disc / IRX Modules:"` filter to the Game Preview live telemetry panel.

## [0.11.1] - 2027-01-01
### Added
- Wired `DiscSession`, `iop::IopRuntime`, and `iop::IrxLoader` directly into `IopRpcHle` and `HomebrewSession`.
- `LOADFILE` (`0x80000006`) now loads and relocates real IRX ELF32 modules from the open ISO/BIN disc session into 2 MiB IOP RAM; when no disc session or loader is attached (or a file/IRX is invalid), it returns an honest error/`CALL_UNSUPPORTED` rather than fabricating a module ID.
- Added `Disc / IRX Modules:` telemetry line (`iso_open`, `reads`, `irx_loaded`) to `FormatStatusReport()`.

## [0.11.0] - 2027-01-01
### Added
- Clean-room IOP/IRX `ET_REL` / `0xFF80` / `0xFF81` ELF32 loader (`runtime/iop/include/ps2sdk/iop/irx_loader.hpp`) with `.iopmod` (`SHT_IOPMOD`) parsing, aligned `SHF_ALLOC` placement inside 2 MiB IOP RAM, `.bss` zero-fill, and verified `R_MIPS_32`, `R_MIPS_26`, and paired `R_MIPS_HI16`/`R_MIPS_LO16` relocations.
- Persistent ISO9660 `DiscSession` (`runtime/homelab/include/ps2sdk/homelab/disc_session.hpp`) with PS2 path normalization (`cdrom0:\...;1`) and honest closed/missing-file errors.
- Standalone integration test suite (`tests/integration/test_v011_integration.cpp`) verifying IRX relocations, error paths, `DiscSession`, and EE syscall/RPC regressions.
- Full reference audit & license compliance matrix (`docs/audit-v0.11.0-integration.md`, updated `docs/THIRD_PARTY_NOTICES.md`) covering `iris-master` (MIT), `PS2Recomp-main` (GPL-3.0 behavioral ref only), `pcsx2-master` (GPL-3.0 behavioral ref only), and noting `ARMSX2` URL was not attached offline.

## [0.10.1] - 2027-01-01

- Hardened IOP RAM access: only KUSEG/KSEG0/KSEG1 2 MiB aliases are accepted; invalid addresses no longer wrap into RAM.
- Unified alias-aware byte-range access and reject unaligned/out-of-range word accesses.
- Added R3000A branch delay-slot handling for BEQ/BNE/J/JAL/JR/JALR; corrected JAL/JALR return addresses to PC+8.
- Added IOP address and control-flow regression tests.
- Synchronized SDK/Android version to 0.10.1 (`versionCode = 62`).
- This is a hardening release, not completion of native ARM64 codegen, IRX relocation, PS2 services, GS/SPU2, or standalone Android game export.

## [0.10.0] - 2027-01-01

### Consolidated hardening
- Synchronized CMake, CLI, Android app, JNI and Homebrew Lab version strings to `0.10.0`; Android `versionCode` is `61`.
- Hardened IOP ELF `ET_EXEC` segment mapping with ELF version/type checks, valid alignment checks, overlap rejection, KUSEG/KSEG0/KSEG1 IOP RAM alias normalization, and duplicate module-name rejection.
- Explicitly rejects relocatable IRX `ET_REL` inputs in the PT_LOAD mapper instead of treating them as loadable executable images.
- Added regression coverage for KSEG0 aliases, duplicate module names, overlapping segments and `ET_REL` rejection.
- Removed checked-in/generated local build binaries from the source archive.
- Updated the implementation status and audit documentation to distinguish source presence, successful compilation, partial runtime behavior and features that remain unimplemented.

### Validation
- Source archive integrity: PASS.
- GCC 14.2.0 C++20 Release build with warnings-as-errors: PASS.
- `ps2recomp` and `ps2sdk` CLI link and version smoke checks: PASS.
- Focused standalone IOP loader smoke tests (alias mapping, duplicate rejection, `ET_REL` rejection, overlap rejection): PASS.
- GoogleTest suite: not run in this environment.
- Android Gradle/NDK APK build: not run in this environment.
- Retail-game boot/gameplay: not tested; no compatibility claim.

### Explicit remaining limitations
- IRX `ET_REL` section allocation, MIPS relocation, import/export resolution, dependency ordering and module start/stop ABI are not implemented.
- LOADFILE RPC remains explicitly unsupported; no fabricated success result is returned.
- Generated C++ still invokes `EeRuntime` semantic helpers; direct native ARM64 instruction lowering is not implemented.
- Full PS2 hardware/service compatibility, complete GS Vulkan rendering, VU microprogram execution and Android audio output are not claimed.

## [0.9.34] - 2027-01-01

### Added
- Added a bounds-checked IOP ELF32 little-endian MIPS `PT_LOAD` mapper. It validates the ELF header, program-header table, segment file/memory sizes, IOP RAM bounds, and entry-point coverage before mutating IOP RAM.
- Added explicit `HomebrewSession::LoadIopModuleFromDisc()` for extracting and mapping a selected IRX/IOP ELF from an already selected ISO/BIN.
- Added unit coverage for valid segment mapping, BSS zero-fill, invalid IOP RAM ranges, and non-MIPS ELF rejection.

### Important limitations
- The new IOP loader maps `PT_LOAD` segments only. It does not implement IRX relocation processing, module start/stop execution, IOP thread scheduling, or the exact LOADFILE RPC ABI.
- LOADFILE RPC remains explicitly unsupported; it is not silently acknowledged as successful.
- This milestone does not claim complete ISO guest mounting, native ARM64 recompilation, Vulkan rendering, or standalone game export.

## [0.9.33] - 2027-01-01

### Correctness and dependency tooling
- Added `ps2recomp dependencies <iso|bin>` to inventory disc entries, identify candidate ELF/IRX files, report BOOT2 and export text or JSON manifests. The report explicitly distinguishes inventory from proven runtime dependency resolution.
- Removed the fabricated LOADFILE response that previously returned a synthetic module ID and success code without loading an IRX. LOADFILE and unknown/unimplemented RPC services are now explicitly reported as unsupported and are not acknowledged with fake output.
- SIF telemetry now records unsupported RPC calls without signalling a completion semaphore for a request that was not serviced.
- Documented the current code-generation boundary: generated C++ uses `EeRuntime` semantic helpers and is not yet a self-contained direct R5900-to-ARM64 translator.
- Bumped SDK version to 0.9.33 and Android `versionCode` to 59.

### Validation
- Host CMake build with CLI and warnings-as-errors: PASS.
- Dependency inventory JSON smoke test on a synthetic ISO: PASS.
- LOADFILE rejection smoke test (no fabricated output, unsupported counter increments): PASS.
- Homebrew Lab / EE syscall header syntax check with warnings-as-errors: PASS.
- Android NDK/Gradle build and device test: not run here.
- Retail-game recompilation and standalone APK execution: not verified.

## [0.9.32] - 2027-01-01

### ISO/BIN launch-path integration
- Homebrew Lab's load action now distinguishes standalone ELF files from ISO9660 disc images by file signature rather than assuming every selected file is an ELF.
- ISO/BIN selection resolves `SYSTEM.CNF`, parses `BOOT2`, extracts the referenced boot ELF, and loads that ELF into the existing EE runtime. The selected disc path and BOOT2 path are shown in the Homebrew Lab status report.
- Added explicit diagnostics when the image is unreadable, `SYSTEM.CNF` is missing, BOOT2 is absent, or boot ELF extraction fails.
- Preserved support for cooked 2048-byte ISO and the raw BIN layouts supported by `Iso9660Extractor`.
- Important limitation: this is BOOT2 extraction/loading, not a complete guest-visible CDVD/FILEIO mount. Retail game assets, IRX modules and runtime RPC reads are still not streamed from the disc; full retail title-screen/gameplay support is not claimed.
- Bumped SDK version to 0.9.32 and Android `versionCode` to 58.

### Validation
- Host CMake configure/build with CLI and warnings-as-errors: PASS.
- `HomebrewSession` header syntax check with warnings-as-errors: PASS.
- Android NDK/Gradle build and device execution: NOT RUN in this environment.
- Retail ISO title-screen/gameplay: NOT VERIFIED.

## v0.9.2 (2026-12-30) — PS2Recomp Reference Integration (EE Syscalls, Swizzled GS VRAM, SCE Symbols)
- **EE Kernel `SYSCALL` Dispatcher** (`runtime/homelab/include/ps2sdk/homelab/ee_syscalls.hpp`): integrated into `HomebrewSession` via `EeRuntime::SetSyscallHandler`. Implements core documented PS2 EE kernel syscalls (`ResetEE=0x01`, `SetGsCrt=0x02`, `Exit=0x04`, `INTC/DMAC` handlers & masks `0x10..0x17`, threads `0x20..0x2F`, `InitMainThread=0x3C`, `InitHeap=0x3D`, `EndOfHeap=0x3E`, semaphores `0x40..0x45`, cache `0x61/0x62/0x64`, `GsGetIMR/GsPutIMR=0x70/0x71`, `SetVSyncFlag=0x73`, SIF `0x76..0x7A`, `GetMemorySize=0x7F`, `InitTLB=0x82`, `SetMemoryMode=0x85`, and negative interrupt-safe IDs). Unknown syscalls are logged honestly as unhandled without silent NOPs.
- **4 MB Swizzled GS VRAM** (`runtime/gs/include/ps2sdk/gs/gs_swizzled_vram.hpp`): clean C++20 implementation of documented PS2 GS page/block/column swizzling for `PSMCT32`, `PSMCT16`/`16S`, `PSMZ16`/`16S`, `PSMT8`, and `PSMT4` with bounds-safe read/write helpers.
- **SCE Library Symbol Recognizer** (`compiler/analysis/include/ps2sdk/analysis/sce_symbols.hpp`): compact constexpr lookup and prefix classifier for `crt0`, `libkernl`, `libgraph`, `libdma`, `libsif`, `libcdvd`, `libpad`, `libspu2`, and `libipu` (keeps APK lean with zero raw multi-MB JSON dump).
- **Third-Party Attribution** (`docs/THIRD_PARTY_NOTICES.md`): documents `ran-j/ps2recomp` (GPL-3.0) reference cross-checks while keeping `PS2-ELF-Recomp-SDK` MIT-licensed.
- **Tests**: added `tests/homebrew/test_v092_ps2recomp_integration.cpp` covering EE syscalls, 4 MB swizzled VRAM round-trips across all pixel formats, and SCE symbol classification.
- Bumped version to `0.9.2` (`versionCode = 29`).

## [0.9.30] - 2027-01-01
### Improved
- Lowered the `Hotspot Regs` / `Hotspot Window` / `Caller Window` reporting threshold from 20% to include multi-instruction loops (`>= 1000` hits in `>= 10000` steps) and added `Current PC Window` so larger loops (like `0x11672c` / `0x109178` at Frame 582) expose their exact disassembly and caller.

## [0.9.29] - 2027-01-01
### Fixed
- **Critical `SIF0` pointer-dereference fix**: `SIF_REG_SUBADDR` (`0x002689d8`) holds a *pointer* (`pkt_addr`) rather than the inline packet buffer itself (confirmed by `SIF0 Handler Window`: `lw $a3, -30248($v1); lbu $v0, 0($a3)`). `v0.9.29` dereferences `pkt_addr = ee.Read32(sub_addr)` before writing the 24-byte `SifCmdSRegData` packet (`cid=0x80000001`, `sreg[0]=1`), allowing the game's own `0x1047a0` handler to consume the packet and set `sreg[0]=1`.

## [0.9.28] - 2027-01-01
### Added
- Added modular `IopRpcHle` (`runtime/homelab/include/ps2sdk/homelab/iop_rpc_hle.hpp`) to route both `SIF_CMD_BIND_RPC` (`0x80000009`) and `SIF_CMD_CALL_RPC` (`0x8000000A`) for standard PS2 IOP services (`LOADFILE`, `IOPHEAP`, `CDVD_INIT`/`CDVD_SCMD`/`CDVD_NCMD`/`CDVD_SEARCH`, `PADMAN`, `FILEIO`, `MCMAN`, `LIBSD`) with clean semaphore signaling and `IOP RPC (Bind/Call):` telemetry.
- Added `SIF0 Handler Window:` (first 12 instructions of registered `DMAC ch=5` handler) when `pkt_psize` remains non-zero after returning, so the exact check inside `0x1047a0` is visible on the next capture.

## [0.9.27] - 2027-01-01
### Added
- Batched documented PS2 EE kernel syscalls from PS2SDK `syscallnr.h`: `RotateThreadReadyQueue` (`0x2B`/`0x2C`), `ReferThreadStatus` (`0x30`/`0x31` — fixes the single missed syscall at `PC=0x00101fe4` in `v0.9.26`), `SleepThread` (`0x32`), `WakeupThread` (`0x33`/`0x34`), `CancelWakeupThread` (`0x35`/`0x36`), `SuspendThread` (`0x37`/`0x38`), `ResumeThread` (`0x39`/`0x3A`), `ReferSemaStatus` (`0x47`/`0x48`), `SetOsdConfigParam` (`0x4A`), `GetOsdConfigParam` (`0x4B`), `PSMode` (`0x7D`), and `MachineType` (`0x7E`).
- Added post-IRQ `pkt_psize` readout to `SIF0 IRQ (Run/Ret):` in `FormatStatusReport()` to confirm whether the guest `DMAC ch=5` handler consumed the `SifCmdSRegData` packet.

## [0.9.26] - 2027-01-01
### Added
- Generic IOP->EE `SIF0` (`DMAC ch=5`) IRQ reply dispatch for `SIF_CMD_INIT_CMD` (`0x80000002`, `opt=1`): writes a standard 24-byte `SifCmdSRegData` packet (`cid=0x80000001`, `index=0`, `value=1`) to `SIF_REG_SUBADDR` (`0x80000001`) and invokes the game's own registered `DMAC ch=5` handler with full 128-bit GPR save/restore via sentinel RA `0xFFFFFFF8` (zero hardcoded game addresses).
- Added `SIF0 IRQ (Run/Ret):` counter to `FormatStatusReport()` and the Game Preview live telemetry panel.

## [0.9.25] - 2027-01-01
### Added
- Handled documented PS2 EE syscall `0x6B` (`sceSifStopDma`) returning `0` (eliminates the 2 missed syscalls seen at `PC=0x001023b4` in `v0.9.24` S9+ telemetry).
- Added `DMAC Handlers:` (`ch`, handler PC, `arg`) diagnostic line to `FormatStatusReport()` and the Game Preview live telemetry panel to inspect the registered `SIF0` (`ch=5`) command handler before dispatching genuine IOP->EE `SIF_CMD_SET_SREG` replies.

## [0.9.24] - 2027-01-01
### Added
- Handled documented PS2 EE syscall `0x7C` (`Deci2Call`) returning `-1` when no DECI2 host debugger is attached (eliminates the 3 missed syscalls seen at `PC=0x00102514` in `v0.9.23` S9+ telemetry).
- Added `SIF Regs:` (`SMFLG`, `MAIN`, `SUB`, `MSCOM`) diagnostic line to `FormatStatusReport()` and the Game Preview live telemetry panel.
- Added `INIT_CMD(opt=..., main=...)` logging for `SIF_CMD_INIT_CMD` (`0x80000002`) inside `SifSetDma` to capture the exact `SIF_REG_MAINADDR` pointer without hardcoding game-specific addresses.

## [0.9.23] - 2027-01-01
### Added
- **`SIF_CMD_RESET_IOP` (`0x80000003`) HLE Completion**: handles `sceSifRebootIop("rom0:UDNL cdrom0:\IOPRP230.IMG")` in `SifSetDma`, re-asserting `SIF_REG_SMFLG (0x4) = 0x00070000` (`SIFINIT | CMDINIT | BOOTEND`) and preserving boot-ready bits across `SifSetReg(0x4, ...)` so `sceSifSyncIop()` completes immediately instead of polling forever at `0x109b74`.
- **`Last Missed Syscall:`** diagnostic line added to `FormatStatusReport()` and the Preview telemetry panel to expose any unhandled EE syscalls.
- Bumped SDK version to `0.9.23` (`versionCode = 50`).

## [0.9.22] - 2027-01-01
### Added
- **`SIF_CMD_BIND_RPC` (`0x80000009`) HLE Reply**: inside `SifSetDma` (`0x77`), decodes the full documented PS2 `SifRpcBindPkt` (`rec_id`, `pkt_addr`, `rpc_id`, `client`, `sid`), populates `SifRpcClientData.server` (`client + 0x24`) with a valid handle (`0x80010000 | sid`), and signals `SifRpcClientData.hdr.sema_id` (`client + 0x08`) to unblock `sceSifBindRpc`.
- Logs exact `BIND_OK(srv=0x...)` status inside `Last SifSetDma:`.
- Bumped SDK version to `0.9.22` (`versionCode = 49`).

## [0.9.21] - 2027-01-01
### Added
- **`SifSetDma` (`0x77`) Packet & `SifCmdHeader` Inspector**: logs real `SifDmaTransfer` descriptor (`len`, `src`, `dst`, `sz`, `attr`) and `SifCmdHeader` (`cid`, `opt`, `sid`) in `Last SifSetDma:` inside `FormatStatusReport()` and the Preview telemetry panel so we can implement exact PS2 SIF RPC bind/call replies (`sceSifBindRpc`) next.
- Bumped SDK version to `0.9.21` (`versionCode = 48`).

## [0.9.20] - 2027-01-01
### Fixed
- **CRITICAL `InitMainThread` (`0x3C`) stack overflow bug**: PS2 SDK `crt0` passes `stack = -1` (`0xFFFFFFFF`) and `stack_size = 0x00100000`. Previously `a1 + a2` wrapped around 32-bit overflow to **`0x000FFFFF`** (1-byte misaligned, right below `.text` at `0x00100000`!), corrupting `$sp` (`0xfff8f`) and `$ra` (`0x12c6`) on `sd/ld` stack frames. Now returns a 16-byte-aligned **`0x01FFFF00`** (top of 32 MB EE RAM) when `stack` is `0` or `0xFFFFFFFF`.
- Bumped SDK version to `0.9.20` (`versionCode = 47`).

## [0.9.19] - 2026-12-31
### Added
- **Unaligned PC Guard & Blame Diagnostics**: `HomebrewSession::StepFrame` now traps immediately on any non-4-byte-aligned `PC` (e.g. `0xfff7a` / `0x115f8e`), reporting the exact branch instruction (`last_branch_pc_`) and registers (`ra`, `sp`, `v0`, `v1`) that caused the bad jump instead of sliding through misaligned memory.
- **Caller Window (`ra`)**: prints 7 decoded instructions around `$ra` right below `Hotspot Window` so helper functions like `0x104260` immediately expose their caller loop (e.g. `0x104ad8`).
- Bumped SDK version to `0.9.19` (`versionCode = 46`).

## [0.9.18] - 2026-12-31
### Fixed
- **Show `Hotspot Window` & `Hotspot Regs` when `PAUSED`**: previously `FormatStatusReport()` only printed `Stall Hint`, `Hotspot Regs`, and the 8-instruction `Hotspot Window` when `state_ == Running`, hiding them whenever the user paused before pressing **Copy**.
- Bumped SDK version to `0.9.18` (`versionCode = 45`).

## [0.9.17] - 2026-12-31
### Added
- **Hotspot Disasm Window & Registers**: when `Stall Hint` triggers in `HomebrewSession::FormatStatusReport()`, it now prints **`Hotspot Regs`** (`v0`, `v1`, `a0`, `a1`, `s0`, `ra`) and an 8-instruction **`Hotspot Window`** disassembly (`hotspot_pc - 12 .. hotspot_pc + 16`) with `>` marking the hotspot line — bypassing the 300-line Disasm tab preview cap.
- Added `Hotspot Regs:` to the `Live Telemetry & Log` panel in `openGamePreviewDialog()`.
- Bumped SDK version to `0.9.17` (`versionCode = 44`).

## [0.9.16] - 2026-12-31
### Fixed
- **Kotlin compile fix in `openGamePreviewDialog`**: fixed a literal newline inside `joinToString("\n")` and invalid escape in `Regex("\s+")` (verified **0** broken string/char literals across all of `MainActivity.kt`).

### Changed
- Added **`Last Frame Time`**, **`Process RSS RAM`**, and **`GS Draw Calls`** to the **Live Telemetry & Log** panel alongside `State`, `Current PC`, `Instructions Exec`, `Frames Executed`, `Measured FPS`, `MMIO Writes`, `EE Syscalls`, `Hotspot PC`, `Stall Hint`, and `Recent Syscalls`.
- Bumped SDK version to `0.9.16` (`versionCode = 43`).

## [0.9.15] - 2026-12-31
### Changed
- **Side-by-Side Game Preview Dialog (`~64% / ~36%`)**: reorganized the expanded `94% × 90%` Preview dialog into a two-column widescreen layout:
  - **Left column**: tall dark `#0A0F1C` `640x448 • 4:3` framebuffer (`FIT_CENTER`, zero stretching).
  - **Right column**: compact **Controls** card (`▶ Play` / `❚❚ Pause` / `▸| Step` / `↻ Restart` 2×2 grid + full-width `■ Stop`) stacked above a scrolling **Live Telemetry & Log** panel.
- Bumped SDK version to `0.9.15` (`versionCode = 42`).

## [0.9.14] - 2026-12-31
### Changed
- **Expanded Game Preview Dialog (`94% × 90%`)**: added `wide = true` sizing to `showStyledDialog(...)` and changed the `640x448` framebuffer `ImageView` from fixed `dp(245)` to `MATCH_PARENT × 0 (weight=1f)` so the game screen fills available space on both Galaxy S9+ and Samsung DeX.
- Bumped SDK version to `0.9.14` (`versionCode = 41`).

## [0.9.13] - 2026-12-30
### Fixed
- **Kotlin compile fix**: replaced a literal newline inside `sb.append('\n')` in `colorizeConsoleText(...)` with a properly escaped `'\n'` character literal.
- Kept button text bright white (`#F8FAFC`) on cobalt primary buttons (`Play`, `Run Game`, `Export .cpp`) across both Midnight Navy and Soft Slate themes.

### Changed
- **Minimal Clean Top Toolbar**: kept only the essential clusters — **File** (`Open ISO/ELF`, `Extract BOOT2`, `Export .cpp`) and **Runtime** (`Preview`, `Lab`) on the left, **`Search symbols...`** and the **`☀ Soft` / `☾ Navy`** pill toggle on the right (no `ReyForge`, `Reset`, or GPU chip crowding the top bar).
- **Moved GPU Badge to Bottom Status Bar**: `● Mali-G72 • Vulkan` now sits cleanly in the bottom footer bar alongside version/status info.
- **Focused Game Preview Control Bar**: wrapped `▶ Play`, `❚❚ Pause`, `▸| Step`, `↻ Restart`, and right-aligned `■ Stop` in a single bordered pill bar inside the Preview dialog.
- Bumped SDK version to `0.9.13` (`versionCode = 40`).

## [0.9.12] - 2026-12-30
### Changed
- **Grouped Pill Toolbar Redesign**: organized the top toolbar into bordered pill clusters separated by hairline dividers — **I/O** (`Open ISO/ELF`, `Extract BOOT2`, `Export .cpp`), **Runtime** (`Preview`, `Lab`, `Reset`), quick **Theme Toggle pill** (`☀ Soft` / `☾ Navy`), and **`EE R5900`** chip (no `ReyForge` chip in the toolbar), underlined with a subtle cobalt accent hairline.
- Works seamlessly in both **Midnight Navy** (dark) and **Soft Slate** (light) themes.
- Bumped SDK version to `0.9.12` (`versionCode = 39`).

## [0.9.11] - 2026-12-30
### Added
- **Soft Slate Light Theme** (terang lembut / anti-silau): palet slate-grey lembut (`#DCE3EC` editor, `#CFD8E4` panel, `#C2CDD9` kontrol, `#C7D2E0` status bar, `#1E293B` teks) dengan kontras syntax highlighting & aksen status yang disesuaikan.
- Menu **`View`** di menu bar untuk berganti antara **Midnight Navy (Gelap)** dan **Soft Slate (Terang Lembut)**, tersimpan otomatis via `SharedPreferences`.
- Bumped SDK version to `0.9.11` (`versionCode = 38`).

## [0.9.10] - 2026-12-30
### Added
- **Developer Engine : ReyForge** branding added to the left sidebar `ENGINE` section, wide-layout status footer, and the styled **About** card dialog.
- Upgraded the **About PS2 ELF Recomp SDK** popup to use the custom midnight-navy `showStyledDialog` card with a `REYFORGE` badge.
- Bumped SDK version to `0.9.10` (`versionCode = 37`).

## [0.9.9] - 2026-12-30
### Changed
- **PS2 Midnight Navy + One Dark Pro UI Theme**: upgraded the Android IDE workbench palette from monochrome dark grey to midnight navy (`#0D1321` editor, `#131B2E` panel, `#1A2540` control, `#1D4ED8` primary action, `#090E1A` status bar, `#24324D`/`#33466B` borders) with sapphire (`#3B82F6`), cyan (`#38BDF8`), emerald (`#22C55E`), amber (`#F59E0B`/`#FBBF24`), violet (`#A78BFA`), teal (`#2DD4BF`), and coral (`#EF4444`) accents.
- **Styled Custom Card Popup Dialogs**: replaced all 5 plain Android popups (`openHomebrewLabDialog`, `openGamePreviewDialog`, `runHomebrewTestSuiteDialog`, `openDebugConsoleDialog`, `openPerfMonitorDialog`) with custom midnight-navy card dialogs featuring accent header strips, status badges (`EE R5900`, `640x448`, `SELFTEST`, `LOGS`, `METRICS`), flat bordered action buttons, `Copy` buttons, color-coded console/log text, and proper `onDismiss` loop cleanup.
- Embedded GS preview frame backdrop updated to `#0A0F1C`.
- Bumped SDK version to `0.9.9` (`versionCode = 36`).

## [0.9.8] - 2026-12-30
### Fixed
- **SIF boot-ready handshake (`sceSifGetReg` `0x7A`)**: seeded default PS2 EE/IOP BIOS registers in `EeSyscallDispatcher::Reset()` (and constructor):
  - `SIF_REG_SMFLG (0x4)` = `0x00070000` (`SIFINIT | CMDINIT | BOOTEND`, unblocking *Harvest Moon*'s `2,459,418`-call `SifGetReg` wait loop at `0x1044a0`).
  - `SIF_REG_MAINADDR (0x80000000)`, `SIF_REG_SUBADDR (0x80000001)`, `SIF_REG_MSCOM (0x80000002)` = `0`.

### Changed
- Added `LastSifGetReg()` diagnostics to `HomebrewSession::FormatStatusReport()` so `last=SifGetReg[0x...]` shows the exact register ID being polled.
- Bumped SDK version to `0.9.8` (`versionCode = 35`).

## [0.9.7] - 2026-12-30
### Fixed
- **Zero UI lag / ANR during Game Preview**: moved `Play`, `Step`, and `Run Game` frame execution off the Android Main Thread onto dedicated daemon worker threads with `AtomicBoolean` cancellation.
- **Reusable framebuffer `Bitmap`**: replaced per-frame `Bitmap.createBitmap(...)` allocation (~1.1 MB/frame GC churn) with `setPixels(...)` on a single pre-allocated `640x448` `Bitmap`.

### Changed
- **Fast zero-alloc `HomebrewSession::StepFrame`**:
  - Eliminated double R5900 decoding per instruction (calls `ee_.StepInterpreter(pc, raw)` directly and invokes `R5900Decoder::Decode` only on error/trap).
  - Replaced per-instruction `std::unordered_map<u32, u32>` hotspot histogram with a zero-allocation 64-slot direct-mapped table sampled every 8th step.
  - Tuned default frame batch to `100,000` instructions/frame for smoother responsiveness on Exynos 9810.
- Bumped SDK version to `0.9.7` (`versionCode = 34`).

## [0.9.6] - 2026-12-30
### Fixed
- **Game Preview auto-Play loop**: replaced single-shot `Step / Play` button in `MainActivity.kt` with separate **`Play`** (continuous `Handler` loop running `250,000` insns/frame until Pause, Stop, trap, or dialog dismiss) and **`Step`** (single frame) buttons, with automatic `stopHomebrewLoop()` on dismiss.
- **Hidden sidebar version string**: updated `android/native/native_bridge.cpp:429` (`"0.9.2 (arm64-v8a)"` -> `"0.9.6 (arm64-v8a)"`).

### Changed
- **Live telemetry inside Game Preview**: displays compact `State`, `Current PC`, `Instructions Exec`, `Frames Executed`, `Measured FPS`, `MMIO Writes (DMA/GS)`, `EE Syscalls`, `Hotspot PC`, `Stall Hint`, `Recent Syscalls`, and `Last Error` directly above the framebuffer each frame.
- Bumped SDK version to `0.9.6` (`versionCode = 33`).

## [0.9.5] - 2026-12-30
### Fixed
- **GitHub Actions `Linux Build` & `Tests` CI**: updated stale version-pinned assertions in `tests/unit/test_differential.cpp:143` and `tests/unit/test_v065_accuracy.cpp:133` from `"Static Recompiler v0.9.1"` to version-agnostic `"Static Recompiler v"` (all 46/46 CTest cases unblocked).
- Aligned sidebar & status bar `sdkVer` in `MainActivity.kt:123` (`"0.9.2"` -> `"0.9.5"`).

### Changed
- Raised default `StepFrame` budget from `20,000` to **`250,000` instructions/frame** (~`1 MB` `.bss` cleared/frame) in `homelab_session.hpp`, `native_bridge.cpp`, and `MainActivity.kt` so `crt0` finishes `.bss` zero-fill ~12.5× faster on Galaxy S9+.
- Lowered `Stall Hint` hotspot threshold from `25%` (`hits * 4 >= steps`) to **`20%`** (`hits * 5 >= steps`) so 4–5 instruction wait loops trigger reliably.
- Bumped SDK version to `0.9.5` (`versionCode = 32`).

## [0.9.4] - 2026-12-30
### Added
- **Execution Trace & Stall Detector** in `HomebrewSession`:
  - Live `MMIO Writes (DMA/GS)` counters hooked into `EeRuntime::MmioWriteFn`.
  - Per-frame `Hotspot PC` histogram with raw encoding and automatic `Stall Hint` when a wait/poll loop absorbs >= 25% of frame steps.
  - `Recent Syscalls (5)` ring buffer capturing the last 5 real EE syscalls (`id(name)`).
- Added `tests/homebrew/test_v094_trace_stall.cpp`.

### Changed
- Aligned remaining hardcoded `v0.9.1`/`v0.9.2`/`v0.9.3` banners in `native_bridge.cpp`, `recompiler.cpp`, `MainActivity.kt`, `homelab_session.hpp`, `perf_monitor.hpp`, and `homebrew_test_suite.hpp` to `v0.9.4` (`versionCode = 31`).

## [0.9.3] - 2026-12-30
### Added
- Decoded, recompiled, and implemented exact runtime semantics for all 22 remaining CFG-reachable traps in *Harvest Moon - Save the Homeland* (`SLUS_202.51`):
  - **MMI3**: `PCPYH` (`sa=0x1B`)
  - **COP2/VU0**: `VMULq` (`funct=0x1C`), `VADDq` (`funct=0x20`), `VMADDbc` (`funct=0x08..0x0B`), `VOPMULA` (`low11=0x2FE`), `VOPMUM` (`funct=0x2E`), `VABS` (`low11=0x1FD`), `VFTOI0` (`low11=0x17C`)
- Added `tests/homebrew/test_v093_reachable_traps.cpp` verifying decoding and exact arithmetic for all 22 raw instruction encodings.

### Changed
- Aligned version headers in Homebrew Testing Suite, Performance Monitor, and Homebrew Lab Status to `v0.9.3` (`versionCode = 30`).

## [0.9.1] - 2026-12-30
### Added
- **DMAC / GS MMIO Hooks (`HomebrewSession`)**: Wired `EeRuntime::SetMmioWriteCallback` for `DMAC CH1 (0x10009000..0x10009030)`, `DMAC CH2 (0x1000A000..0x1000A030)`, and `GS BGCOLOR (0x120000E0)` straight into `GraphicsBridge`.
- **Built-in Demo Homebrew ELF (`Demo ELF` button)**: Added `HomebrewSession::BuildDemoSpriteElf()` — real R5900 machine code that writes a GIF `A+D` sprite packet and kicks DMAC CH2 via MMIO to render live Amber & Teal sprites inside **Game Preview**.
- **VU0 `Q`-Register Ops (`VDIV`, `VSQRT`, `VRSQRT`)**: Implemented verified encodings (`0x4a0003bc`, `0x4a0003bd`, `0x4a0003be`) resolving the top remaining reachable traps (`0x4a0303bd`, `0x4a0503bd`, `0x4a0703bd`) on *Harvest Moon - Save the Homeland*.

## [0.9.0] - 2026-12-30
### Added
- **Homebrew Lab & Game Preview** (`runtime/homelab/include/ps2sdk/homelab/`):
  - `HomebrewSession` integrating `EeRuntime` (32 MB RAM + R5900 interpreter with branch delay slots), `GraphicsBridge` (DMAC/VIF1/GIF/GS/VU1), `IopRuntime`, `SifInterface`, `Spu2State`, `IntcState`, `EeTimers`, and DualShock 2 active-low `PadState`.
  - Real `RealPerfMonitor` (`steady_clock` frame timing, `/proc/self/statm` RSS RAM, `getrusage` CPU time — zero fabricated FPS).
  - `HomebrewTestSuite` running 11 real subsystem checks (`PASS` / `FAIL` / `SKIPPED` / `NOT IMPLEMENTED`).
  - Honest unsupported-instruction halting (zero silent NOPs).
- **Android JNI & UI Integration**:
  - Added 16 JNI exports (`nativeHomebrew*`) in `android/native/native_bridge.cpp`.
  - Wired **Homebrew Lab**, **Game Preview**, **Homebrew Test Suite (11)**, **Debug Console (filtered)**, **Real Performance Monitor**, hardware keyboard/gamepad forwarding (`onKeyDown`/`onKeyUp`), and lifecycle hooks (`onPause`/`onResume`/`onTrimMemory`/`onDestroy`) into `MainActivity.kt`.
- **Tests**: Added `tests/homebrew/test_homelab_suite.cpp` (11/11 PASS + honest unsupported-instruction trap check).

## [0.8.4] - 2026-12-30
### Added
- **COP2 / VU0 Special2 Accumulator Ops**: Implemented verified `VMULAbc` (`0x4a0001bc..0x4a0001bf`) and `VMADDAbc` (`0x4a0000bc..0x4a0000bf`) with a 4-lane `vu0_acc_` accumulator in `EeRuntime`, resolving top remaining reachable traps (`0x4be611bc`, `0x4be618bd`, `0x4be620be`) on *Harvest Moon - Save the Homeland*.
- **GS Alpha Blending & CLUT4 Palette Sampling**: Added `PlotPixelAlpha`, `DrawAlphaSprite`, `SampleVramClut4`, and `DrawClut4SpriteFromVram` to `GraphicsBridge`, plus live CLUT4 diagonal sprite and semi-transparent alpha overlay self-checks on the Android `Vulkan` tab.
- **Unit Test**: Added `tests/unit/test_v084_acc_clut_alpha.cpp`.

# Changelog

## [0.6.2] - 2026-12-30
- Fixed GoogleTest target linkage for the VU1 runtime tests.
- Set deterministic FetchContent extraction timestamps for GoogleTest.
- Synchronized CMake, Android Gradle, and JNI version reporting to 0.6.2.
- Removed the misleading fallback GPU badge when Vulkan probing is unavailable.
- Updated implementation status and verification documentation to accurately distinguish host build success from unverified Android, tests, GPU rendering, and game compatibility.


All notable changes to **PS2-ELF-Recomp-SDK** are documented in this file.

## [0.6.1] - 2026-12-30

### Fixed
- **R5900 Critical Primary Opcodes (`compiler/mips`, `compiler/ir`, `compiler/recompiler`, `runtime/ee`)**: Added decoding, disassembly, IR classification, interpreter semantics, and C++20 codegen for `0x19: DADDIU`, `0x1A: LDL`, and `0x1B: LDR`.
- **Android JNI Linking (`android/native/CMakeLists.txt`)**: Fixed missing `compiler/ir/src/ir.cpp` and `${PS2SDK_ROOT}/compiler/ir/include`, plus added `runtime/vif/include`, `compiler/project/include`, `runtime/vu1/src/vu1_runtime.cpp`, and `runtime/vu1/include`.
- **COP2 / VU0 Transfers (`compiler/mips`, `runtime/ee`, `compiler/recompiler`)**: Connected `CFC2`, `CTC2`, `QMFC2`, `QMTC2`, `LQC2`, and `SQC2` to `EeRuntime`'s COP2 register file (VF00 hardwired to `{0,0,0,1.0f}`, VI00 hardwired to `0`). Unsupported COP2 macro instructions remain explicitly diagnosed.
- **Generated C++20 Clean Compilation (`compiler/recompiler/src/recompiler.cpp`)**: Emit only `goto`-referenced labels so generated `.cpp` files compile cleanly under `-Wall -Wextra -Wpedantic -Werror`.
- **Honest Vulkan Reporting (`graphics/vulkan/include/ps2sdk/vulkan/vk_backend.hpp`)**: Removed hardcoded `supports_swapchain = true` from `GsVulkanBackend`; added `RenderStageStatus` and `DeviceCapabilities::is_gpu_backend` to distinguish software GS staging from real GPU Vulkan rendering/presentation.

### Added
- **Standalone VU1 Runtime (`runtime/vu1/`)**: Separate `ps2sdk::vu1::Vu1Runtime` module with 16 KB micro memory, 16 KB data memory, `TOP`/`TOPS`/`ITOP`/`ITOPS` VIF1 latching, `ExecuteMscal`, `RecordDma1Transfer`, and `XGKICK` callback.
- **v0.6.1 Tests (`tests/unit/test_v061_fixes.cpp`)**: Added 5 dedicated tests covering `DADDIU`, `LDL`/`LDR`, `COP2`/`VU0`, standalone `VU1`, and honest Vulkan reporting (**33/33 tests passing**).
- **Version Sync**: Updated consistently to `0.6.1` (`versionCode = 9` on Android).

## [0.6.0] - 2026-12-29

### Added
- **Audit & Dependency Map**: `docs/audit-v0.5.1.md` and `docs/implementation-status.md`.
- **Advanced Function & CFG Analyzer (`compiler/analysis`)**: Added `BasicBlock::predecessors`, `XrefKind`, `CrossReference`, `FunctionInfo`, `AnalysisDatabase`, and `FunctionAnalyzer::Analyze()` with symbol hints, direct/indirect calls, return detection, recursion detection, and jump-table candidate hints.
- **Typed Linear IR & Safe Optimizer (`compiler/ir`)**: Added `IrOp`, `IrInstr`, `IrBasicBlock`, `IrFunction`, `IrModule`, `IrBuilder::Build()`, and configurable `OptLevel::{O0, O1, O2}` passes (dead NOP removal outside delay slots, dead writes to `$zero`, redundant self-move elimination, and safe intra-block constant folding invalidated on branches/calls/loads/system/unsupported ops).
- **EE State Serialization (`runtime/ee`)**: Added `EeSnapshot`, `EeRuntime::SaveState()`, and `EeRuntime::LoadState()`.
- **VU0/VU1 Upgrades (`runtime/vu0`)**: Added `VuStatusFlags`, `MacFlags`, `ClipFlags`, `VAbs`, `VMin`, `VMax`, `VDiv`, `VSqrt`, `VRsqrt`, `VClipW`, `ExecuteMicroStep()`, and `RunMicroProgram()`.
- **IOP R3000A Subset Interpreter (`runtime/iop`)**: Added HI/LO, interrupt status/mask registers, timers, `StepInstruction()`, and `RunSteps()`.
- **VIF Packet Decoder (`runtime/vif`)**: Added `VifCmd`, `VifCode`, `VifState`, and `VifPacketDecoder::DecodeWords()` supporting `STCYCL`, `OFFSET`, `BASE`, `ITOP`, `STMOD`, `MSKPATH3`, `MARK`, `STMASK`, `STROW`, `STCOL`, `MPG`, `MSCAL`/`MSCALF`/`MSCNT`, `DIRECT`/`DIRECTHL`, and `UNPACK` length decoding.
- **GS Depth/Scissor/Alpha/Blend (`runtime/gs`)**: Added 32-bit `zbuffer`, `SCISSOR_1`, `TEST_1` (ATE/ATST/AREF/ZTE/ZTST), `ALPHA_1` blending, `Line`, `LineStrip`, `TriangleStrip`, and `TriangleFan` rasterization.
- **Vulkan Known-Scene Staging Verification (`graphics/vulkan`)**: Added `GsVulkanBackend::RenderTestScene()` returning `TestSceneResult` with center/corner pixel verification.
- **SPU2 ADPCM Decoder & Stereo Mixer (`runtime/spu2`)**: Replaced silence stub with Sony PS2 VAG/ADPCM 16-byte block decoder (`DecodeAdpcmBlock`), voice pitch phase accumulator, ADSR release phase, and non-silent stereo PCM mixing.
- **Per-Game Project Generator (`compiler/project`)**: Added `ProjectGenerator::Generate()` producing `game.toml`, `CMakeLists.txt`, `src/generated_game.cpp`, `include/game_config.hpp`, `reports/analysis.json`, `assets/`, and `logs/`.
- **CLI v0.6.0 (`compiler/cli`)**: Added `disassemble`, `project`, and expanded `benchmark` across EE, VU0, IOP, VIF, GS, Vulkan test scene, and SPU2 ADPCM.
- **Tests (`tests/unit/test_v060_subsystems.cpp`)**: Added 9 new unit tests bringing total to 28/28 passing tests under `g++ 12.2.0 -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror`.

### Changed
- Integrated `compiler/ir` and `AnalysisDatabase` into `StaticRecompiler` (`RecompileOptions` with default `OptLevel::O1`).
- Synchronized version to `0.6.0` (`versionCode = 8` on Android) across CMake, CLI, recompiler banner, Vulkan probe, Android Gradle, JNI bridge, and `MainActivity.kt` (charcoal + amber-gold UI preserved intact).

### Known Limitations
- Hardware `VkDevice`/`VkSwapchain` rendering is abstracted behind `IVulkanBackend`; headless Linux tests validate the GS-connected staging backend (`GsVulkanBackend`).
- Android APK/NDK compilation and Clang CI require GitHub Actions or a local NDK toolchain (not installed in the sandbox VM).

## [0.5.1] - 2026-12-29
- Initial v0.5.1 release with upgraded R5900 decoder/recompiler, differential tests, charcoal + amber-gold Android Studio UI fix, and unified `game.toml` CLI workflow.


## v0.6.3
- Pipeline diagnostics and project integration fixes.


## v0.8.3
- **GS Textured Sprite Sampling from VRAM Staging (`runtime/gs/include/ps2sdk/gs/graphics_bridge.hpp`)**: added `SampleVramRgba32` and `DrawTexturedSpriteFromVram` to render nearest-neighbor RGBA32 textures uploaded via `GIF IMAGE` onto the `640×448` framebuffer (updated telemetry header to `v0.8.3` with `GS Draw / TexSprites`).
- **Live Textured Checkerboard Preview (`android/native/native_bridge.cpp`, `MainActivity.kt`)**: uploads an 8×8 RGBA32 checkerboard texture (`16` QWC / `256 B`) via `GIF IMAGE` and renders a textured sprite alongside `PATH1/PATH2/PATH3` inside the `Vulkan` tab.
- **R5900 COP2 / VU0 Broadcast Vector Ops (`VADDx/y/z/w`, `VSUBx/y/z/w`, `VMULx/y/z/w`)**: added decoding, disassembly, C++20 translation, and `EeRuntime::ExecVu0MacroBc` IEEE-754 broadcast lane-masked execution (`VF00` hardwired), resolving `0x4b0318c1` (`vaddy.x`) seen in *Harvest Moon - Save the Homeland*.
- Bumped SDK version to `0.8.3` and Android `versionCode` to `25`.

## v0.8.2
- **GIF `IMAGE` VRAM Staging (`runtime/gs/include/ps2sdk/gs/graphics_bridge.hpp`)**: stores decoded `IMAGE` quadwords into a bounded staging buffer (capped at 1 MB) and tracks `vram_bytes_uploaded` in telemetry (updated report header to `v0.8.2`).
- **Live `VU1 MPG/MSCAL` + `GIF IMAGE` Self-Check (`android/native/native_bridge.cpp`)**: the Android `Vulkan` tab now exercises `MPG` microcode upload, `MSCAL` execution (`VADD.xyzw vf3, vf1, vf2`), and a 4-QWC `GIF IMAGE` VRAM upload (`64 B`) alongside `PATH1/PATH2/PATH3` rendering.
- **R5900 COP2 / VU0 Macro Vector Ops (`VADD`, `VSUB`, `VMUL`, `VMAX`, `VMIN`)**: added decoding, disassembly, C++20 translation, and `EeRuntime::ExecVu0MacroVec` IEEE-754 lane-masked execution (`VF00` hardwired), addressing the #1 remaining reachable trap in *Harvest Moon - Save the Homeland* (`0x4bc31128` = `vadd`).
- Bumped SDK version to `0.8.2` and Android `versionCode` to `24`.

## v0.8.1
- **Full `PATH1 + PATH2 + PATH3` Self-Check on Android (`android/native/native_bridge.cpp`)**: the `Vulkan` tab now exercises all three PS2 GIF submission paths end-to-end into the `640×448` RGBA32 `GsState` framebuffer (Amber `PATH3` DMAC CH2 GIF chain, Teal `PATH2` DMAC CH1 VIF1 `DIRECT`, Silver `PATH1` VU1 `XGKICK`).
- **Live Framebuffer Preview (`MainActivity.kt`)**: added `nativeGetLastFramebufferArgb()` (RGBA→ARGB_8888) and an inline monochrome-framed `ImageView` preview inside the `Vulkan` tab so rendered GS sprites are visible directly on Samsung DeX / Android.
- Bumped SDK version to `0.8.1` and Android `versionCode` to `23`.

## v0.8.0
- **Unified Graphics Bridge (`runtime/gs/include/ps2sdk/gs/graphics_bridge.hpp`)**: connects all three PS2 graphics submission paths end-to-end into `GsState` (RGBA32 `640×448` framebuffer + depth/alpha/scissor/blend) with Vulkan staging `PresentCallback`:
  - **PATH1**: `VU1 XGKICK` → `GIF` → `GS`
  - **PATH2**: `DMAC CH1 (VIF1)` → `VIF1` (`MPG`/`MSCAL`/`DIRECT`/`DIRECTHL`) → `GIF` → `GS`
  - **PATH3**: `DMAC CH2 (GIF)` (normal & source-chain `CNT`/`NEXT`/`REF`/`CALL`/`RET`/`END`) → `GIF` (`PACKED`/`REGLIST`/`IMAGE`) → `GS`
- **Live Vulkan Tab Telemetry (`android/native/native_bridge.cpp`)**: added live `GraphicsBridge` pipeline self-check and telemetry readout to the `Vulkan` tab.
- **End-to-End Test (`tests/unit/test_v080_graphics_bridge.cpp`)**: verifies `PATH1`, `PATH2`, `PATH3`, GS RGBA32 pixel output (`116` pixels across 2 sprites), and frame present callback (**PASS**).
- Bumped SDK version to `0.8.0` and Android `versionCode` to `22`.

## v0.7.3
- **Samsung DeX Mouse-Wheel Fix (`MainActivity.kt`)**: overridden `HorizontalScrollView.onGenericMotionEvent` in code editor panes so vertical mouse-wheel scrolling (`AXIS_VSCROLL`) passes cleanly to the outer vertical `ScrollView` instead of drifting code horizontally to the left.
- **UI Polish**: cleaned up toolbar search hint (`Search symbols...`, `205dp` wide) so placeholder text no longer clips on DeX.
- **R5900 `CACHE` Instruction (`0x2F`)**: added `Opcode::Cache` decoding, disassembly (`cache`), interpreter step, and C++20 translation (`/* cache (coherent host memory) */`) to resolve reachable cache-control traps seen in real game ELFs.
- Bumped SDK version to `0.7.3` and Android `versionCode` to `21`.

## v0.7.2
- **CFG Reachability Analysis (`compiler/analysis/include/ps2sdk/analysis/reachability.hpp`)**: non-destructive BFS worklist seeded from ELF `entry`, R5900 function prologues (`addiu $sp, $sp, -N`, 16-byte aligned), and direct `JAL` targets; accurately follows branches, jumps, and delay slots to separate true reachable code from embedded float/ASCII/jump-table data in `.text`.
- **Per-Trap PC & ±2 Instruction Context (`android/native/native_bridge.cpp`)**: upgraded Traps report with `CFG Reachability` breakdown, `Most frequent REACHABLE unsupported encodings`, and `Top Trap Context (±2 Neighboring Instructions)` blocks showing exact `PC` and decoded neighboring words.
- **Multi-File CMake Project Export (`.zip`)**: added `File → Export CMake Project (.zip)...` in Android UI, splitting recompiled C++20 output into ~1,500-line `src/regions/region_*.cpp` files alongside `CMakeLists.txt`, `include/regions.hpp`, `src/main.cpp`, `project.json`, `README.md`, and `reports/traps_report.txt`.
- Added unit test `tests/unit/test_v072_reachability.cpp` (PASS: `reachable=8, total=10, seeds=3`).
- Bumped SDK version to `0.7.2` and Android `versionCode` to `20`.

## v0.7.1
- Fixed top-left logo rendering using `ColorMatrixColorFilter` grayscale (`saturation = 0f`) instead of `PorterDuff.Mode.SRC_ATOP` so icon detail remains sharp in monochrome.
- Refined `Export .cpp` primary toolbar button from bright white to subtle elevated matte charcoal (`#323232`) with crisp `#6E6E6E` border and `#F4F4F4` text.
- Upgraded `File`, `Build`, `Tools`, `Vulkan`, and `Help` menu items to real Android `PopupMenu` dropdowns (including `Export Traps Report (.txt)` and `About` dialog).
- Added live `Search symbols / raw=...` filter box in the toolbar with one-tap clear button.
- Added one-tap `Copy` buttons in every editor pane header, horizontal scrolling (no awkward line wrap), and thin line-number gutters.
- Added `Traps` report export (`.txt`) via `ACTION_CREATE_DOCUMENT`.
- Bumped SDK version to `0.7.1` and Android `versionCode` to `19`.

## v0.7.0
- Redesigned Android/DeX UI into a flat Windows Dark **monochrome IDE** layout (`#181818` editor, `#1F1F1F` panels, `#2D2D2D` 1px hairline borders, sharp `2–3dp` corners, zero colored accents on UI chrome).
- Added slim title bar, interactive desktop menu strip (`File`, `Build`, `Tools`, `Vulkan`, `Help`), flat toolbar (`Open ISO/ELF`, `Extract BOOT2`, light-gray primary `Export .cpp`, `Reset`), docked left `Explorer` sidebar (`PROJECT`, `RUNTIME`, `ENGINE`), flat editor tabs with thin neutral top indicator bar, 1px splitter between Disasm & C++20 panes, and bottom Windows-style status bar.
- Reserved color exclusively for **syntax highlighting** inside R5900 Disassembly (addresses, mnemonics, registers, immediates, comments) and C++20 output (keywords, types, functions, strings, numbers, comments).
- Bumped SDK version to `0.7.0` and Android `versionCode` to `18`.

## v0.6.9

- **Game title & BOOT2 ELF name in Android header:** `nativeExtractBootElf` now returns `<out_path>|<boot2_name>` from `SYSTEM.CNF`. The hero header shows the actual game title (from the picked ISO/BIN/ELF filename) plus size and real ELF ID (e.g. `1,67 MB • SLUS_202.51 • ISO/BIN Disc`) instead of generic `extracted_boot2.elf`.
- **Animated amber-gold loading indicator:** Replaced plain `"Loading on background thread..."` text with an animated indeterminate amber-gold `ProgressBar` and contextual status label across Overview, Disasm, C++20, Traps, Vulkan, BOOT2 extraction, and C++20 export.
- Bumped SDK version to `0.6.9` and Android `versionCode` to `17`.

## v0.6.8

- **Non-destructive Traps heuristic classifier (`android/native/native_bridge.cpp`):** Tags unsupported words with `float=<val>f`, `ascii="<str>"`, `mask/int`, or `CODE` without hiding any trap, prints separate `Likely real code` vs `Likely embedded data` counts, and adds a dedicated **Most frequent LIKELY REAL CODE unsupported encodings** section.
- **COP2 / VU0 `VNOP` & `VWAITQ`:** Decodes, disassembles, interprets, and translates `VNOP` (`0x4A0002FF`) and `VWAITQ` (`0x4A0003BF`).
- **Regression tests:** Added `tests/unit/test_v068_vnop.cpp`.
- Bumped SDK version to `0.6.8` and Android `versionCode` to `16`.

## v0.6.7

- **MMI1 unsigned saturating arithmetic:** Added `PADDUH` (`sa=0x14`), `PSUBUH` (`sa=0x15`), `PADDUB` (`sa=0x18`), and `PSUBUB` (`sa=0x19`) across decoder, disassembler, `EeRuntime` (`ExecMmiUsat`), and C++20 code generator. Closes the `6,133+` `MMI1 sa=24` (`PADDUB`) traps observed in retail `extracted_boot2.elf`.
- **Regression tests:** Added `tests/unit/test_v067_mmi1_usat.cpp` verifying exact real-world encodings and saturation clamping edge cases.
- Bumped SDK version to `0.6.7` and Android `versionCode` to `15`.

## v0.6.6

- **COP1.S FPU multiply-accumulate & min/max:** Added `SUBA.S` (`0x19`), `MULA.S` (`0x1A`), `MADD.S` (`0x1C`), `MSUB.S` (`0x1D`), `MADDA.S` (`0x1E`), `MSUBA.S` (`0x1F`), `MAX.S` (`0x28`), and `MIN.S` (`0x29`) in decoder, disassembler, `EeRuntime`, and C++20 code generator.
- **MMI0 / MMI1 & MMI shifts:** Added `PCGTW`/`PCGTH`/`PCGTB`, `PCEQW`/`PCEQH`/`PCEQB`, `PMAXH`/`PMINH`, `PADDSW`/`PSUBSW`/`PADDSH`/`PSUBSH`/`PADDSB`/`PSUBSB`, `PEXTLW`/`PEXTLH`/`PEXTLB`, `PEXTUW`/`PEXTUH`/`PEXTUB`, `PPACW`/`PPACH`/`PPACB`, `QFSRV` (uses `SA` register), and `PSLLH`/`PSRLH`/`PSRAH`/`PSLLW`/`PSRLW`/`PSRAW`.
- **Android Traps report breakdown:** Updated `android/native/native_bridge.cpp` (`FormatUnsupported`) to print `Confirmed code`, `Probable code`, `Unknown region`, and `Excluded data regions` / bytes at the top of the Traps view.
- **Regression tests:** Added `tests/unit/test_v066_mmi_fpu.cpp` verifying exact real-world encodings from `extracted_boot2.elf`.
- Bumped SDK version to `0.6.6` and Android `versionCode` to `14`.

## v0.6.5

- **ELF-aware code vs data analysis:** `ElfAnalyzer` now prefers `SHF_ALLOC | SHF_EXECINSTR` section headers (`ConfirmedCode`) before falling back to `PT_LOAD | PF_X` segments (`ProbableCode`) for stripped ELFs, excluding non-executable allocated data sections (`.rodata`/`.data`/strings/constants) into `excluded_data_regions`.
- **R5900 instruction accuracy:** Added `SDL` (`0x2C`), `SDR` (`0x2D`), `MTSAB` (`REGIMM rt=0x18`), and `MTSAH` (`REGIMM rt=0x19`) across decoder, disassembler, IR classifier, `EeRuntime` (`sa_` register + save/load state), and C++20 code generator.
- **Categorized unsupported instruction report:** Added `confidence`, `source_region`, `function_name`, and `count` to `UnsupportedInstructionRecord`, plus `confirmed_unsupported`, `probable_unsupported`, `unknown_unsupported`, `excluded_data_regions`, and `excluded_data_bytes` counters on `RecompileOutput`.
- **Regression tests:** Added `tests/unit/test_v065_accuracy.cpp` covering ELF `.text`/`.rodata` separation, stripped ELF fallback, `SDL`/`SDR` + `LDL`/`LDR` round-trips across all 8 byte alignments, `MTSAB`/`MTSAH`, and MMI/COP1/COP2 checks.
- Bumped SDK version to `0.6.5` and Android `versionCode` to `13`.

## v0.6.4

- Added streaming support for raw PlayStation 2 BIN disc images with 2352-byte and 2448-byte sectors (Mode 1 and Mode 2/Form 1 layouts), alongside cooked 2048-byte ISO images.
- Android binary classification probes the raw BIN PVD location and the BOOT2 extraction action now accepts ISO/BIN disc images.
- CLI `extract`, `inspect`, and `recompile` accept PS2 BIN disc images; `recompile` extracts BOOT2 from `SYSTEM.CNF` without loading the full disc image into memory.
- Bumped SDK version to 0.6.4 and Android versionCode to 12.

## [0.9.31] - 2027-01-01

### Audit / runtime capability clarification
- Audited the supplied `v0.9.30` source tree and verified the host CMake/CLI targets compile with warnings-as-errors enabled.
- Documented the exact boundary between ISO extraction, ELF loading, Homebrew Lab execution, and a retail-game runtime. The existing `IopRpcHle` returns placeholder success values for several RPC services; this is not equivalent to reading disc files or completing IOP module initialization.
- Clarified that the Game Preview displays the current GS framebuffer generated by the Homebrew Lab runtime; it is not an independent PS2 game player. A retail game will not reliably reach title screen until IOP RPC, CDVD/FILEIO, IOP module loading, device services, EE/VU instruction coverage, DMA/VIF/GIF/GS synchronization, and audio are implemented and validated.

### Validation
- Host configure/build: PASS (`PS2SDK_BUILD_TESTS=OFF`, `PS2SDK_BUILD_CLI=ON`).
- Android APK build and device runtime: NOT RUN in this environment.
- Retail ISO title-screen / normal gameplay: NOT VERIFIED and not claimed.

## [0.14.3] - 2027-01-02

### Fixed
- **CFG fallthrough edges:** basic-block splits caused by branch targets and entry points now retain ordinary sequential fallthrough edges and predecessor links. Previously, non-branch blocks split at leaders could become disconnected in the graph, corrupting IR reachability and downstream analysis.
- **Executable-range discontinuities:** instruction-address gaps now start a new basic block and do not create fabricated fallthrough edges across unmapped bytes.
- **Entry-point boundaries:** an ELF entry point located inside an executable region is now represented as a CFG leader rather than being ignored in favor of the first decoded instruction.
- Added regression tests for ordinary fallthrough/predecessor edges, discontinuous address ranges, and entry points inside executable regions.

### Validation
- Linux Release host build completed for all SDK libraries and both CLI targets with GCC 14.2.0.
- GoogleTest was not available locally; the unit-test target was not executed in this environment.

## v0.15.0 - upstream source import and licensing

- Changed the combined SDK distribution license to GPL-3.0 and included the full license text.
- Vendored selected PS2Recomp recompiler, runtime and IOP source trees.
- Vendored selected PCSX2 R5900/MMI/COP0/VU implementation sources.
- Vendored selected ARMSX2 ARM64 GS vector and VU AOT sources.
- Vendored the HMAWL disc extraction utility source.
- Added upstream inventory and explicit integration-status documentation.
- Imported sources are preserved with upstream license files; they are not yet linked into the SDK build graph. Functional integration requires adapters and differential tests.

## [0.15.1] - 2027-01-02

### Decoder integration
- Expanded R5900 MMI0/MMI1/MMI2/MMI3 decoding using the upstream PS2Recomp MMI field definitions and the vendored PCSX2 opcode inventory as cross-checks.
- Added missing MMI opcode identities and disassembly for PEXT5/PPAC5, PABSW/PABSH, PADSBH, multiply/accumulate, permutation, and additional MMI2/MMI3 operations.
- Added regression coverage for the newly mapped groups and an invalid sub-function.

### Scope
- These changes improve decode/analysis coverage only. They do not yet implement semantic execution or C++ emission for every newly recognized MMI operation.

## [0.15.4] - 2027-01-02

### Added
- Implemented the EE interpreter semantics for `PMADDUW` using two independent
  unsigned 32x32-to-64 multiply-accumulate lanes and the corresponding HI/LO
  pipeline state.
- Extended the manual MMI regression executable to validate `PMADDUW`, including
  accumulator seeding through `PMTHI`/`PMTLO` and result propagation to GPR/HI/LO.

### Validation
- GCC 14.2 Release build with warnings-as-errors: passed.
- Manual MMI multiply/divide/accumulate regression: passed.

### Limitations
- `PMADDW`/`PMSUBW` and the halfword multiply-accumulate family remain unimplemented;
  they are not claimed as supported by this release.
- COP0/COP2 completeness, Android ARM64 runtime integration, and full HMSTH
  exported-game execution remain outstanding.

## [0.15.7] - 2027-01-02 (work in progress)

### COP0 exception semantics
- Exception entry now sets Cause.BD and records the branch address in EPC when an exception occurs in a delay slot.
- Exception entry preserves Cause pending-interrupt bits, sets Status.EXL, and clears pending branch state.
- ERET now returns through ErrorEPC when ERL is set; otherwise it returns through EPC, clearing the corresponding status bit.
- Added manual and GoogleTest regression coverage for delay-slot exception metadata and ERET return selection.

### Validation boundaries
- GCC 14.2 C++20 Release build with warnings-as-errors: PASS.
- Standalone COP0 exception regression: PASS.
- Standalone extended MMI regression: PASS.
- Full GoogleTest suite: NOT RUN (expected GTest target unavailable locally).
- TLB operations, interrupt delivery/vector behavior, Android APK, and HMSTH gameplay remain unverified.

## v0.16.1

- Closed a static-recompiler lowering gap for the R5900 MMI multiply/divide pipeline family.
- `PMADDW`, `PMSUBW`, `PMULTW`, `PDIVW`, `PMADDH`, `PHMADH`, `PMSUBH`, `PHMSBH`, `PMULTH`, `PDIVBW`, `PMADDUW`, `PMULTUW`, and `PDIVUW` now route through the existing EE interpreter implementation when emitted into static C++.
- Added a regression test ensuring these decoded MMI opcodes no longer become generic unsupported traps in generated code.
- This is a correctness-first interpreter fallback, not a claim of optimized native MMI lowering. `PMFHL` / `PMTHL` remain unimplemented and explicitly unsupported.

## [0.16.2] - 2027-01-02

- Added R5900 MMI `PMFHL` decode for the five documented transfer modes and `PMTHL.LW` decode.
- Implemented PMFHL low-word, upper-word, signed-saturating-word, low-halfword, and signed-saturating-halfword result formation from both HI/LO pipelines.
- Implemented PMTHL.LW writes to all four HI/LO pipeline words while preserving each accumulator's upper 32 bits.
- Routed both operations through the interpreter fallback in static C++ output so generated projects retain the same runtime semantics.
- Added decoder, interpreter-state, and static-lowering regression tests.

## [0.16.2] - 2027-01-02

- Added R5900 MMI PMFHL mode decoding (LW/UW/SLW/LH/SH) and PMTHL.LW decoding.
- Implemented both operations in the EE interpreter and connected static recompilation through the interpreter fallback.
- Added PMFHL/PMTHL regression coverage and synchronized Android/JNI/CLI/export version metadata.
