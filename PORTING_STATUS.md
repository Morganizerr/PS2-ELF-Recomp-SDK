## v0.19.36 update

Release metadata is now synchronized across root CMake, CLI, JNI, Kotlin, Android Gradle, and generated project metadata. `tools/validate_sdk_release.py` now checks v0.19.36 rather than the stale v0.19.19 value. This fixes the reported 12/13 CI preflight failure; it is a version/build-metadata correction, not a new PS2 runtime capability. Android APK and retail boot remain unverified.

## v0.19.35 update

Valid LOADFILE RPC calls now finish their EE-side transaction on backend/path/module failures: the receive buffer receives `0xFFFFFFFF` when valid and the client completion semaphore is propagated. `handled=true` means the RPC transport was completed; `supported=false` preserves the distinction that the module operation failed. The regression smoke verifies the missing-backend path. This does not add asynchronous guest callbacks or prove retail IRX startup. SDK/Android native validation results are recorded in `reports/v0.19.35-loadfile-error-completion.md`; APK and retail boot remain unverified.

## v0.19.34 — lazy, bounded ISO/BIN file reads

- `DiscSession` now exposes indexed file-size lookup and offset-range reads.
- IOP virtual-disc file handles retain the path and size instead of copying the complete file into a second host-memory buffer; reads fetch only the requested range.
- Adapter regression verifies repeated offset reads and bounded EOF; ISO/BIN smoke verifies cooked ISO and raw 2352-byte BIN layouts.
- SDK bridge/CDVD/EE/upstream IOP build, Android vendored adapter compile, and Android native-port syntax check pass. APK and retail boot were not run. Complete FILEIO/CDVD RPC, asynchronous SIF completion, EE/IOP timing, and full GS/VIF/VU/SPU2 startup remain incomplete.

## v0.19.31 update

- Preserved upstream RPC `signalCompletion` and `signalNowaitCompletion` independently through the Android host bridge. A handled RPC no longer automatically signals the EE client semaphore when upstream did not request completion.
- Corrected CDVD host paths: `CdImage` resolves to the selected ISO/BIN file, while `CdRoot` resolves to its containing directory. Android now supplies both separately. Adapter smoke verifies opening and reading the actual image path.
- SDK build, RPC completion regression, adapter smoke, and Android native syntax check pass. This is not full asynchronous RPC support and does not establish retail boot readiness. APK/gameplay were not run. See `reports/v0.19.31-rpc-completion-policy.md`.

## v0.19.30 update

- Fixed duplicate invocation of the upstream RPC dispatch callback: one guest SIF RPC call now reaches the backend once, avoiding duplicate side effects for synchronous services.
- Regression coverage asserts exactly one backend dispatch, reply-buffer visibility, and completion semaphore propagation.
- SDK build and manual RPC regression pass. This does not close asynchronous callback/nowait semantics, full IOP cycle scheduling, complete disc filesystem/CDVD behavior, or graphics/audio integration. Retail boot is not yet declared ready.

## v0.19.29 update

EE-originated RPC calls for upstream-registered services now route through the same `ps2x::iop::IopSubsystem` that owns loaded IRX modules and HLE services. Bind validation uses `canBindRpc`; unsupported service IDs are rejected instead of receiving fabricated server handles. Call dispatch passes SID/function/client/server, send and receive guest buffers, mode, and call token into upstream `RpcRequest`. Handled synchronous replies propagate the EE client semaphore to the syscall dispatcher after the upstream service has completed. Regression smoke test passed for request propagation, reply visibility, and completion propagation. Full asynchronous RPC callbacks/nowait/cancellation, cycle scheduling, complete CDVD/IOP VFS, IOP thread/IRX lifecycle, VIF/GIF/GS/VU/SPU2 remain incomplete. Android APK and retail gameplay are not verified. See `reports/v0.19.29-ee-iop-rpc-dispatch.md`.

## v0.19.28 update

- Android EE SIF DMA now routes through the adapter lifecycle and notifies upstream IOP services before and after the transfer.
- SDK bridge, adapter smoke, full host-native build, 4,087-function registry check, scheduler/ELF smoke, and JNI syntax compile passed.
- APK and retail boot were not run. This release is **not ready for retail HMSTH boot testing**; RPC completion, guest-visible interrupt ordering, cycle scheduling, and full IOP disc services remain.

# v0.19.26 Update

The Android LOADFILE path now routes ISO-extracted IRX bytes into the same upstream `ps2xIOP::IopSubsystem` instance used by the native app. It stages bytes in upstream IOP RAM, calls `loadModuleBuffer`, and releases the temporary staging allocation after the load attempt. `IopRpcHle` exposes an injectable module-load callback while retaining the SDK IRX loader fallback for standalone use.

Validation for this revision is limited to compilation and a callback regression smoke test. This does not establish retail IRX compatibility, SIF0 guest interrupt delivery, complete RPC completion behavior, complete IOP VFS coverage, or gameplay readiness. APK build and retail boot remain unverified.

# PS2-ELF-Recomp-SDK porting status

SDK version: **0.19.36**

## v0.19.4 SDK application update

- Added root and app Gradle Kotlin DSL build files that were missing from the previous source archive.
- Added the AppCompat theme resource referenced by the Android manifest.
- Configured Android application build for compile SDK 35, Java/Kotlin 17, CMake 3.22.1, NDK 26.3.11579264 and `arm64-v8a`.
- Synchronized version strings across CMake, CLI, JNI, Kotlin UI, generated project metadata and Homebrew Lab report headers.
- Added `tools/validate_sdk_release.py` and a CI preflight step.
- Corrected the SDK archive root folder name to v0.19.4.

This release fixes Android project/build metadata. It does not complete PS2 hardware emulation or establish game compatibility.

## Latest measured HMSTH recompilation baseline (v0.19.2)

Input: `Harvest Moon - Save the Homeland(1).bin`  
BOOT2: `SLUS_202.51` (1,472,560 bytes)

- Generated functions: 4,089
- Generated dispatch registrations: 4,089
- Translated instructions: 363,095
- Unsupported occurrences: 4,905
- Statically reachable unsupported occurrences: 2,199
- Candidate starts from entry point: 1
- Candidate starts from executable-region start: 1
- Candidate starts from direct call targets: 2,108
- Candidate starts from post-return heuristic: 2,602
- Candidate starts from symbols: 0
- `export_ready_for_porting`: **false**

Function-start provenance categories overlap and are not unique function totals. These metrics are the v0.19.2 baseline; v0.19.4 has not been used to claim a new HMSTH recompilation result.

## Subsystem status

| Area | Status | Boundary |
|---|---|---|
| ELF32 parser and PT_LOAD analysis | Implemented | ELF32 little-endian path; validation required for each input |
| ISO9660 / raw BIN extraction | Implemented | Reads SYSTEM.CNF and extracts BOOT2; not a complete CDVD device protocol |
| R5900 decoder | Partial | Explicit unsupported instruction reporting remains |
| CFG / function discovery | Partial | Indirect control flow and code/data boundaries can remain ambiguous |
| Typed IR / C++ generation | Partial | Generated code depends on EE semantic helpers |
| EE runtime | Partial | Does not provide complete PS2 EE device/MMIO/exception timing behavior |
| VU0 / VU1 | Partial | Not full microprogram-compatible execution |
| IOP / IRX | Partial | IRX ET_REL relocation and full module loader are not complete |
| DMAC / SIF | Partial | Components exist; complete device integration/arbitration is not established |
| VIF / GIF | Partial | Core command paths exist; full title compatibility is not established |
| GS / Vulkan | Staging / partial | Not a complete hardware-accurate renderer |
| SPU2 | Partial | ADPCM/mixer foundations; Android audio output not established |
| Android SDK app | Build configuration added in v0.19.4 | APK must be verified by CI and installed/device-tested |
| Retail game gameplay | Not verified | No playable HMSTH claim |

## v0.19.2 direct disc-to-BOOT2 path

The reusable CDVD helper resolves SYSTEM.CNF -> BOOT2, extracts the BOOT ELF, analyzes it and loads PT_LOAD/BSS into EE memory. The Android native application exposes ISO/raw BIN selection. This proves a disc boot-image loading path only; it does not implement BIOS boot, persistent EE execution, IOP startup, complete device protocols or gameplay.

## v0.19.4 verification plan

1. Run release metadata and export-regression scripts.
2. Complete the host CMake Release build with warnings-as-errors.
3. Run GoogleTest in CI when dependency retrieval is available.
4. Run Android ARM64 Gradle/NDK build in GitHub Actions.
5. Install the APK and verify Homebrew Lab on a physical Android device.
6. Only then resume HMSTH runtime integration and game-specific testing.

No Android APK or retail-game gameplay is claimed until those steps have passed.


## Historical: v0.19.8 Android build correction

The GitHub Actions failure was traced to `find_library(vulkan)` running with `ANDROID_PLATFORM=android-23`. The Vulkan NDK loader stub is available from API 24. The app `minSdk` is now 24, and CMake includes an explicit API-level guard. This addresses the reported CMake configure failure; a fresh GitHub Actions run is still required to verify the complete Android build and APK.


## Current SDK version

At v0.19.8, Android minimum API was 24 to satisfy the NDK Vulkan loader link. The reported CMake configure error is addressed in source; complete Android CI success remains pending.


## Historical: v0.19.8 compiler audit note

The HMSTH v0.19.6 report remains the measured baseline (4,905 unsupported records; 2,199 statically reachable). v0.19.8 corrects stale generated-source/version metadata and the regression test that failed to track version changes. It does not claim an instruction-coverage reduction. Suspected embedded data must be proven with control-flow and section evidence before it can be excluded from instruction coverage.


## v0.19.9 R5900 coverage update

Implemented DMULT, DMULTU, DDIV and DDIVU in the decoder, generated C++ lowering and EE interpreter/runtime. Host build passes with warnings-as-errors. HMSTH recompilation now reports 4,481 unsupported occurrences and 2,037 statically reachable unsupported occurrences (down from 4,905 and 2,199 respectively). Export readiness remains false. No Git push has been performed.


## Current status — v0.19.9

SDK version: **0.19.9**. Host compiler and generated HMSTH C++ syntax checks pass. Unsupported occurrences are 4,481, including 2,037 statically reachable candidates. Android NDK build and gameplay remain pending. Do not push this version until the user requests it.


## Current status — v0.19.10

HMSTH BOOT2 `SLUS_202.51` recompilation emits 4,087 functions and translates 299,465 instructions with zero unsupported instructions in emitted code. Two long post-return data candidates are excluded and documented; neither has a direct branch/call target. Indirect-only entry remains a residual risk. SDK host build passes with warnings-as-errors; Android native host build and finite dispatch/ELF-loader smoke test pass. Android APK build and device gameplay remain unverified.

## v0.19.11 EE scheduler foundation

A persistent budgeted EE interpreter scheduler is available through `ps2sdk/ee/ee_scheduler.hpp`. It preserves the guest PC across slices, handles normal branch delay slots and branch-likely nullification, samples acceptable interrupts at instruction boundaries, and stops on unsupported instructions or a sentinel PC. This is not cycle-accurate hardware scheduling and does not close the IOP/DMAC/VIF/GIF/GS/VU/SPU2 compatibility gaps. Host build and a standalone branch/delay-slot/slice regression passed; GoogleTest and Android APK builds were not run.


## v0.19.13 EE execution-session integration

- Added `EeExecutionSession`, which owns an EE runtime and persistent scheduler.
- `BootElf` resets EE state, validates and loads PT_LOAD/BSS using the existing ELF loader, then starts at the ELF entry point.
- `RunFrame` executes a bounded interpreter slice while preserving the scheduler state between calls.
- Added a GoogleTest integration case using a synthetic PS2 ELF to verify ELF loading, entry-point selection, and execution through the session.
- A standalone equivalent smoke harness compiled with `-Wall -Wextra -Wpedantic -Werror` and passed (`entry=0x00100000`, `$t0=42`).
- This does not initialize IOP/IRX, SIF, DMAC, VIF/GIF/GS, VU microprograms, CDVD device protocol, or SPU2. It is not evidence of retail-game boot or gameplay.
- Host Release build with warnings-as-errors passed. GoogleTest suite and Android NDK/APK build were not run in this environment.
- HMSTH recompilation metrics are unchanged from the v0.19.10 analysis; this change is runtime integration only.


## v0.19.19 IOP/IRX loader correctness

- IRX section mapping and relocations now execute against a staged IOP RAM snapshot; failures leave live IOP RAM unchanged.
- Duplicate module names are rejected after resolving both fallback and `.iopmod` names.
- Relocation table sizes and linked symbol-table indices are bounds-checked.
- Standalone regression harness: `tests/manual/iop_irx_transaction_regression.cpp` (compiled with C++20, `-Wall -Wextra -Wpedantic -Werror`; PASS).
- The same IOP/IRX headers are synchronized into the HMSTH Android project's vendored runtime.

This does not yet execute IRX module init routines and does not establish complete IOP/SIF/CDVD compatibility.


## v0.19.19 IOP interpreter stepping correctness

- Instruction fetch now validates alignment and mapped IOP RAM before decoding, avoiding invalid addresses being interpreted as the `Read32` zero fallback (NOP).
- Unsupported instructions preserve the prior PC and pending branch/delay-slot state; the timer and executed-step counter advance only after successful execution.
- Unaligned LW/SW are rejected by the currently implemented subset rather than silently returning zero or discarding writes.
- `tests/manual/iop_step_transaction_regression.cpp` passed as a standalone C++20 `-Wall -Wextra -Wpedantic -Werror` regression.

The IOP interpreter remains a limited R3000A subset. COP0 exception/interrupt semantics, full instruction coverage, IRX init execution, and full IOP device integration remain incomplete.


## v0.19.20 update
- `ps2xIOP` is now compiled as target `ps2_iop` from the top-level CMake project.
- `ps2sdk_ee` links `ps2_iop` transitively.
- This is build/link integration, not proof of a working EE↔IOP bridge or playable HMSTH.

## v0.19.21 update

The upstream IOP subsystem now has a concrete EE memory host adapter and is instantiated in the HMSTH native project. SIF DMA/RPC transport, cycle scheduling, ISO VFS mounting, audio, and memory-card integration remain open; retail boot is not verified. See `reports/v0.19.21-ee-iop-bridge.md`.


## v0.19.22 update

A bidirectional SIF DMA memory-transfer primitive is implemented in the EE/IOP host adapter. EE-to-IOP `SetDma` and IOP-to-EE `GetOtherData` are range-validated and notify IOP services before/after successful copies. Standalone regression coverage passes in both directions. This primitive is not yet connected to the app EE syscall descriptor path; RPC packet completion, EE-cycle scheduling, ISO/BIN IOP VFS mounting, SPU2, and memory-card integration remain open. Full APK and retail gameplay are not verified. See `reports/v0.19.22-sif-dma-bridge.md`.


## v0.19.23 update

The HMSTH native app now installs `EeSyscallDispatcher` as the EE runtime syscall handler. `sceSifSetDma` dispatch routes its decoded first descriptor through a platform callback that performs range-checked EE guest-memory reads and IOP RAM writes. The standalone end-to-end syscall regression verified actual EE guest RAM to upstream IOP RAM copying, the native translation-unit syntax check passed, and the full host executable plus its built-in scheduler/native-dispatch/ELF loader smoke test passed. This is not complete SIF/RPC transport: chained descriptors, completion interrupts, `sendSifCommand`, full RPC reply flow, cycle scheduling, and ISO/BIN IOP VFS mounting remain incomplete. APK and retail gameplay are not verified. See `reports/v0.19.23-ee-sif-syscall-bridge.md`.


## v0.19.24 update

The IOP host adapter now accepts validated IOP-originated SIF command packets into a bounded 64-entry queue (maximum 4096 bytes per packet), with byte-preserving dequeue, backpressure, and dropped-packet accounting. Adapter smoke tests cover enqueue/dequeue, invalid packet rejection, and queue capacity. This does not yet deliver commands into the EE SIF0 interrupt/command handler or complete RPC replies. The Android app reports queue depth and drops. APK and retail gameplay are not verified. See `reports/v0.19.24-iop-ee-sif-command-queue.md`.


## v0.19.25 — disc-backed IOP RPC attachment
- Android native runtime now attaches `IopRpcHle` to a persistent `DiscSession`, SDK `IopRuntime`, and `IrxLoader`.
- Successful ISO/BIN BOOT2 extraction is followed by opening the persistent ISO9660 session; failure is surfaced in status without invalidating the already-loaded BOOT ELF.
- `LOADFILE` RPC can now reach the real disc file reader and IRX relocation loader rather than always failing because its backends were unattached. Actual retail module success depends on the image containing a supported IRX and relocation set.
- New ELF/disc loads reset the disc session, IOP RAM, and IRX loader state.
- Not complete: full SIF0 guest packet consumption/interrupt/reply path, full IOP VFS services, EE/IOP scheduling, audio, memory cards, graphics pipeline. Android APK and retail gameplay have not been tested in this revision.


## v0.19.27 — EE-side SIF0 command pump

- Added queue peek so commands remain pending until EE has installed SUBADDR and a valid DMAC channel-5 handler.
- Android native port now validates the queued packet header command ID, copies the exact packet into the EE receive buffer, enters the registered channel-5 guest handler, and restores saved GPR/PC state when the handler returns through a private sentinel.
- Scheduler can resume without resetting cumulative instruction count.
- This is a bounded host-to-guest dispatch bridge; it does not establish cycle-accurate scheduling or prove all RPC completion semantics. The IOP is not yet advanced from measured EE cycles in the Android run loop.
- Android APK and retail HMSTH boot/gameplay remain unverified.

## v0.19.32 — IOP CD-ROM virtual file bridge

- `EeIopHostAdapter` now supports an injected disc-file reader and maps valid `cdrom0:` / `cdrom:` paths to byte-backed virtual file handles.
- The Android native port connects that reader to its persistent `DiscSession`, so upstream IOP host-file operations can read files from the actual ISO/BIN image instead of interpreting the image's parent directory as a mounted filesystem.
- The bridge preserves file size, offset reads, and handle close semantics; host0 filesystem access remains rooted and traversal-checked.
- Adapter regression covers case-insensitive device prefixes, `;1` ISO version suffix removal, virtual file open/size/offset-read/close.
- This does not complete all IOP FILEIO/CDVD RPCs, asynchronous RPC completion, EE/IOP timing, graphics, audio, or retail boot. APK and gameplay remain unverified.


## v0.19.33 — indexed ISO file-range reads
- ISO9660 `IsoEntry` retains the file extent LBA, and `Iso9660Extractor::ExtractFileRange` reads a bounded byte range directly from that extent without rescanning the directory tree.
- `DiscSession` builds a normalized case-insensitive file index at open and uses indexed entries for `HasFile` and file reads.
- Regression coverage verifies extent metadata and offset reads for both cooked ISO and raw BIN sector layouts.
- This improves the real-disc IOP file path but does not establish full retail CDVD RPC semantics, asynchronous SIF completion, accurate EE/IOP cycle scheduling, GS/VIF/VU, SPU2, or retail boot. Android APK and gameplay remain unverified.
