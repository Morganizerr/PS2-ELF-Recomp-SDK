## v0.19.36 — release version metadata synchronization

- Synchronized the root CMake project, CLI, JNI bridge, Kotlin UI, Android Gradle versionName, and generated project metadata to v0.19.36.
- Fixed the release validator's stale expected version so it validates the actual release instead of the historical v0.19.19 string.
- Incremented Android versionCode to 205. No runtime behavior changes are claimed in this metadata/validation correction.

## v0.19.35 — LOADFILE failure completion

- Valid LOADFILE RPC transactions now complete even when the disc session, module-loader backend, request path, or IRX load is unavailable or fails.
- Failure replies write the documented error sentinel (`0xFFFFFFFF`) when the EE receive buffer is valid and propagate the client's completion semaphore, while keeping `supported=false` so operation failure is not confused with a successful module load.
- Added regression coverage proving a missing LOADFILE backend returns an error and signals the waiting EE client instead of leaving it blocked.
- This is synchronous error completion only; asynchronous RPC callbacks, guest callback execution, cycle-accurate EE/IOP scheduling, full retail FILEIO/CDVD services, and GS/VIF/VU/SPU2 remain incomplete. Android APK and retail boot have not been run.

## v0.19.34

- Replaced whole-file buffering for IOP `cdrom0:` virtual handles with indexed, bounded ISO/BIN range reads.
- Added file-size lookup and range-read regression coverage, including EOF bounds and cooked ISO/raw BIN layouts.
- Android native adapter and vendored runtime are synchronized. APK and retail boot were not run; full FILEIO/CDVD protocol remains incomplete.

## v0.19.31

- Preserve upstream synchronous RPC completion policy, including separate ordinary and NOWAIT completion flags.
- Do not signal the EE client semaphore merely because an upstream service reports its request as handled.
- Add regression coverage for handled requests that intentionally do not request completion.
- Separate the actual ISO/BIN `CdImage` path from the containing `CdRoot` directory so upstream CDVD can open the selected image file instead of attempting to open its parent directory.
- Add host file open/read regression for the CDVD image path.
- Android APK and retail boot are not tested; asynchronous callback lifecycle and full retail CDVD behavior remain incomplete.

## v0.19.30

- Removed a duplicated upstream EE-to-IOP RPC dispatch path that could invoke the same synchronous service twice for one SIF RPC packet.
- Strengthened the RPC regression test to require exactly one backend dispatch and verify guest reply visibility and semaphore propagation.
- Kept the Android vendored SDK header and regression test synchronized with the standalone SDK.
- Validation: SDK bridge/EE/CDVD/MIPS targets build with warnings-as-errors; RPC regression passes. Android APK and retail boot remain unverified.

## v0.19.29

- Added Android EE-originated RPC routing into the upstream `IopSubsystem::handleRpc` implementation for registered service SIDs.
- Bind validation now rejects SIDs not advertised by the active upstream IOP service registry instead of manufacturing a server handle.
- Preserved EE guest send/receive buffers as EE addresses through the IopHost adapter; no cross-space numeric-address aliasing is used.
- Propagated synchronous RPC completion to the EE client's semaphore after an upstream handler returns successfully.
- Added a standalone regression for bind validation, RPC metadata/buffer forwarding, reply visibility, and completion propagation.
- This does not complete asynchronous RPC callback timing, cycle scheduling, full IOP VFS/CDVD, or the graphics/audio path; retail boot is not yet ready to test.

## v0.19.28

- Routed Android EE `sceSifSetDma` through `EeIopHostAdapter::TransferSifDma` instead of a raw JNI-layer RAM copy.
- Upstream IOP services now receive `BeforeCopy` and `AfterCopy` notifications for this EE-to-IOP SIF DMA path.
- Validation: SDK bridge and adapter smoke PASS; full host-native project build PASS; generated registry 4,087/4,087 PASS; scheduler/ELF smoke PASS; Android JNI syntax compile PASS.
- APK and retail boot not run. Not ready for retail boot testing; RPC completion, SIF0 guest completion, timing, and full IOP disc services remain.

## v0.19.27

- Added non-destructive peek support and explicit reset for the bounded IOP-to-EE SIF command queue; game reloads now discard stale queued commands.
- Added an Android EE-side SIF0 pump that waits for a valid SUBADDR and registered DMAC channel-5 handler, validates the packet command ID, copies the exact upstream packet into guest receive memory, and dispatches the guest handler with a bounded return sentinel.
- Added resumable EE scheduler support so a completed SIF0 handler can restore the interrupted guest context without resetting cumulative instruction accounting.
- Added SIF0 dispatch/return/rejection counters to Android native status.
- Validation is limited to SDK build, adapter queue regression, and native-port syntax; no claim of complete SIF/RPC boot or retail gameplay.

## v0.19.26

- Added an injectable IOP module-load backend to `IopRpcHle`, allowing the Android port to route disc-backed LOADFILE images into the same upstream `ps2xIOP::IopSubsystem` that owns the live IOP services.
- Android LOADFILE now stages the extracted IRX in upstream IOP RAM, invokes `loadModuleBuffer`, and frees the temporary staging allocation after the upstream loader returns.
- The SDK IRX loader remains available as a standalone fallback when no upstream module-load callback is configured.
- Added a manual regression smoke test for callback dispatch, module-ID propagation, and explicit backend rejection.
- This closes the previous split-runtime LOADFILE loading path; it does not complete SIF0 interrupt delivery, RPC completion semantics, full IOP filesystem services, or EE/IOP cycle scheduling.

# Changelog

## v0.19.25
- Connected the Android app's EE SIF RPC router to a persistent `DiscSession`, SDK `IopRuntime`, and `IrxLoader`.
- After ISO/BIN BOOT2 extraction, the app now opens a persistent disc index for RPC `LOADFILE` requests.
- Reset disc session, IOP runtime, and IRX module state when loading a new ELF/disc to prevent stale module state.
- Added RPC bind/call, unsupported-call, loaded-IRX, and disc-read counters to native status.
- This is real disc-backed IRX load plumbing; it does not claim full SIF0 completion/interrupt delivery or a complete IOP VFS.

## v0.19.24 — bounded IOP-to-EE SIF command transport

- Added a bounded, thread-safe IOP-to-EE SIF command packet queue with byte-preserving enqueue/dequeue, validation, backpressure and drop accounting.
- Added adapter regression coverage and Android status counters.
- EE-side SIF0 interrupt delivery and RPC completion remain unimplemented.

## v0.19.23 — EE syscall to SIF DMA memory bridge

- Added an injectable SIF DMA callback to `EeSyscallDispatcher` and routed the decoded `sceSifSetDma` descriptor through it.
- Wired the HMSTH Android native runtime's EE syscall handler to the dispatcher.
- Connected the descriptor callback to bounded EE guest-memory reads and upstream IOP RAM writes; failed range/memory operations are reported in the last DMA summary.
- Added a standalone regression proving `sceSifSetDma` invokes the configured callback with the decoded source, destination, and byte count.
- This is the EE syscall-to-memory-copy connection only. It does not implement full descriptor-chain semantics, SIF completion interrupts, EE-side `sendSifCommand`, complete RPC reply flow, or retail game compatibility.

## v0.19.22 — bidirectional SIF DMA bridge primitive

- Added validated EE-to-IOP `SetDma` and IOP-to-EE `GetOtherData` transfer operations to `EeIopHostAdapter`.
- IOP services receive before/after transfer notifications around successful memory movement.
- Added regression coverage for both transfer directions with separate EE and IOP addresses.
- Synchronized the implementation and smoke test into the HMSTH embedded runtime.
- The transfer primitive is not yet connected to the EE syscall/SIF DMA descriptor path; SIF RPC dispatch, cycle scheduling, ISO VFS, audio, and memory-card integration remain incomplete.

## v0.19.21 — EE/IOP host bridge foundation

- Added a concrete EE-backed host adapter for upstream ps2xIOP.
- Connected the HMSTH native application to an instantiated upstream IOP subsystem and its diagnostics.
- Added EE/IOP host-adapter smoke coverage. SIF/RPC transport and retail boot remain unverified.

# Changelog

## 0.19.20
- Added the upstream `ps2xIOP` subsystem as a compiled CMake dependency instead of leaving its IOP CPU, module loader, kernel imports, SIF/RPC, CDVD, and SPU2 sources as unbuilt vendored code.
- Linked `ps2sdk_ee` against `ps2_iop` so downstream EE runtime consumers receive the IOP library transitively.
- Kept upstream standalone tests disabled in the default build; no claim is made that IOP is fully integrated into the HMSTH boot path.

## v0.19.14 — HMSTH persistent EE scheduler integration

- Added the EE scheduler source/header to the native Android port template.
- Android native entry now starts the scheduler after BOOT ELF/ISO-BIN loading and executes bounded instruction slices, preserving PC/branch state between button presses.
- Updated the native test UI label to describe slice execution accurately.
- Host native project build and dispatch/ELF loader smoke test passed after integration.
- JNI translation unit passed a host C++20 syntax check with warnings-as-errors.
- Android APK/device gameplay are not claimed: Android SDK/NDK are not installed in this build environment, and full IOP/CDVD/DMAC/VU/GS/SPU2 integration remains incomplete.

## v0.19.13 — EE ELF execution session

- Added `EeExecutionSession` to connect validated ELF loading with persistent, budgeted EE execution.
- Added an integration regression test for ELF boot and execution.
- Documented the remaining PS2 device/runtime limitations; no gameplay compatibility claim.

## v0.19.12 — EE scheduler lifecycle correctness

- Added an explicit `Stopped` slice result so a caller-requested stop is not
  misreported as reaching the return sentinel.
- Made `RunSlice(0)` a side-effect-free query: it does not consume a nullified
  delay slot, accept an interrupt, execute an instruction, or change guest PC.
- Added regression coverage for zero-budget and explicit-stop behavior.
- Verified the complete host SDK/CLI build with warnings treated as errors.
- Verified the two scheduler lifecycle cases with a standalone regression harness.

Limitations: this does not add cycle-accurate timing, IOP scheduling, device
concurrency, or connect the scheduler to the HMSTH Android game loop.

## v0.19.10 — HMSTH code/data boundary correction

- Added conservative post-return candidate classification with explicit data-boundary records.
- Excluded two large post-return regions from code emission after checking for padding/unsupported-word evidence and confirming no direct branch/call references.
- HMSTH recomp now emits 4,087 functions and 299,465 translated instructions with zero unsupported instructions in emitted code.
- Added regression coverage for preserving small post-return leaf functions and excluding long data-like tails.
- Refreshed the Android native project generated registry/runtime to match the new function set.
- Host native CMake build and dispatch/ELF-loader smoke test pass. Android APK and device gameplay remain unverified.

## v0.19.9 — R5900 64-bit multiply/divide coverage

- Added decoder support for DMULT, DMULTU, DDIV and DDIVU (SPECIAL funct 0x1C–0x1F).
- Added EE runtime semantics, interpreter dispatch and static C++ lowering for the four instructions.
- Added decoder and runtime regression tests, including unsigned 128-bit product and signed division remainder cases.
- Recompiled HMSTH: unsupported occurrences reduced from 4,905 to 4,481; statically reachable unsupported reduced from 2,199 to 2,037.
- This does not establish port readiness; remaining unsupported instructions still require analysis and implementation.

# Changelog

## v0.19.8 — HMSTH analysis and Android export consistency

- Expanded the diagnostic embedded-data heuristic to flag plausible finite IEEE-754 values in unsupported COP0 encodings, not only CO-format encodings. Candidates remain unsupported and are never silently skipped.
- Refreshed the embedded Android native-port template with the current Homebrew Lab headers.
- Added/updated release metadata for v0.19.8.
- Rebuilt the host compiler and regenerated the HMSTH analysis report from `SLUS_202.51`.
- HMSTH remains **not port-ready**: 4,905 unsupported candidates remain, including 2,199 statically reachable candidates.

— Compiler metadata and regression-test correction

- Corrected the generated C++ source banner, which incorrectly reported v0.19.3.
- Updated CLI, JNI, Kotlin UI, Gradle, and CMake version metadata to v0.19.7.
- Repaired the Android export/version regression test, which was still hard-coded to v0.19.3.
- No unsupported instruction was reclassified as supported; HMSTH trap counts remain an explicit audit gate.

## v0.19.6 — Remove false-positive CMake API guard

- Removed the redundant CMake API-level fatal-error guard that incorrectly stopped configuration even when Gradle passed `CMAKE_SYSTEM_VERSION=24` and `ANDROID_PLATFORM=android-24`.
- Kept Android `minSdk = 24` and native Vulkan loader discovery through `find_library(vulkan)`.
- Updated SDK, CLI, JNI, Kotlin UI, and Android application version metadata to 0.19.6.
- Android CI/build still requires a fresh GitHub Actions run; this source correction is not a claim that the APK has built successfully.

# Changelog

## v0.19.5 — Android Vulkan API-level fix

- Fixed the Android CMake configure failure `Could not find vulkan` by raising the app minimum SDK from API 23 to API 24, the first Android API level with the native Vulkan loader interface.
- Kept the Vulkan link required because the Android JNI bridge directly calls Vulkan entry points.
- Added an explicit CMake API-level diagnostic and release-validator check to prevent the Gradle `minSdk` and Vulkan link requirements drifting apart.
- Updated SDK, CLI, JNI, Kotlin UI, and Android application version metadata to 0.19.5.
- Android 10 / API 29 devices remain within the supported minimum.


## [0.19.4] - 2027-01-02

### Fixed
- Added the missing root and app Gradle Kotlin build scripts for the SDK Android application.
- Added the AppCompat theme resource referenced by the Android manifest.
- Aligned Android Gradle configuration with compile SDK 35, Java/Kotlin 17, CMake 3.22.1, NDK 26.3 and the `arm64-v8a` ABI.
- Corrected SDK version reporting across CMake, CLI, JNI, Kotlin UI, generated project metadata and Homebrew Lab reports.
- Fixed the release archive root directory identity so the v0.19.4 ZIP no longer contains a v0.19.1-named root folder.

### Added
- Added `tools/validate_sdk_release.py` to fail CI when required Android build files or version metadata are missing/mismatched.
- Added Android project metadata validation before the GitHub Actions APK build.

### Validation boundaries
- Host CMake build and regression checks are run for this release.
- Android APK build is only considered verified if the GitHub Actions Android job completes successfully; no device gameplay is implied.
- PS2 subsystem implementations remain partial as described in `PORTING_STATUS.md`.

## v0.18.9
- Added conservative function-boundary/unsupported-cluster diagnostics for HMSTH.
- Reports address spans, reachable candidate density within unsupported records, repeated raw encodings, and suspiciously large gaps; these are triage signals only.
- Does not suppress unsupported instructions, alter translation semantics, or change export readiness.


## v0.18.6
- Added EE COP2 scalar MFC2/MTC2 transfers with VF lane selection.
- Added R5900 MADD and MADDU decode, interpreter semantics, and native recompiler emission.
- Added regression coverage for COP2 lane transfers and HI/LO multiply-accumulate behavior.
- No unsupported entries are suppressed by heuristics; reserved encodings remain reported.

## [0.17.9] - 2027-01-02

### Added
- Added standalone EE DMAC global register state for D_CTRL, D_STAT, and D_PCR.
- Added D_STAT channel completion status, write-one-to-clear status handling, and write-one-to-toggle channel masks.
- Added a DMAC interrupt-line callback driven by pending enabled channel status and bus-error status.
- Added regression tests for DMAC status/mask transitions, register round trips, and chain completion.

### Notes
- DMAC is still a standalone controller component. The EE MMIO address decoder and COP0 interrupt/coprocessor-condition wiring are not yet integrated.
- Channel priority/arbitration, real device-side transfer behavior, and complete PS2 interrupt-controller semantics remain future work.

## [0.17.8] - 2027-01-02
### Added
- Added regression coverage for all four COP0 condition branches (BC0F/BC0T/BC0FL/BC0TL), including target calculation, delay-slot behavior, branch-likely nullification, and snapshot persistence.
- Registered `tests/unit/test_v0177_cop0_branches.cpp` in the unit-test target so the regression cases are included when GoogleTest is available.
### Validation scope
- This release adds regression coverage only; it does not claim that DMAC STAT/PCR drives the COP0 condition signal.
- HMSTH export readiness and full gameplay remain unverified.

## v0.17.6
- Added conservative IEEE-754 float-constant candidate detection for COP0 CO-shaped unsupported words in executable regions.
- Candidates remain unsupported; no code is silently discarded and export readiness is unchanged.

## [0.17.6] - 2027-01-02

- Added unsupported subopcode (`primary_opcode`, `rs`, `funct`) summary to JSON reports.
- Added top-64 raw encoding frequency summary with reachable counts for triage.
- Kept all heuristic candidates unsupported; no automatic data exclusion.

## [0.17.4] - 2027-01-02

- Added R5900 MOVCI (MOVF/MOVT) decoding and lowering with all eight FPU condition codes.
- Extended COP1 condition-code state and FCSR synchronization, including snapshot version 2 with version-1 compatibility.
- Added register trap instruction decoding and exception semantics (TGE/TGEU/TLT/TLTU/TEQ/TNE).
- Added regression coverage for MOVCI condition-code selection and trap exception behavior.

## [0.17.3] - 2027-01-02

### Added
- Added a conservative embedded-data candidate heuristic for unsupported 32-bit words: printable-byte and repeated-byte patterns are flagged for manual review.
- Added per-record `suspected_embedded_data` and `data_heuristic_reason` fields plus an aggregate candidate count to the JSON report.
- Explicitly retained heuristic candidates in the unsupported count and port-readiness gate; no candidate is silently removed or treated as translated.
- Extended the export-readiness integration regression to validate the new report fields and aggregate count.

### Validation
- Host Release build completed with GCC 14.2.0 and warnings-as-errors.
- Recompiled the supplied Harvest Moon BIN directly: 4,089 generated functions, 359,777 translated instructions, 8,223 unsupported instructions.
- JSON report parsed and heuristic count matched the per-record flags.

### Limitations
- Embedded-data candidates are heuristics, not proof. They require cross-reference and control-flow validation before exclusion.
- Export remains not ready for porting while unsupported instructions remain.
- Android APK and gameplay are not validated by this change.

## [0.17.7] - 2027-01-02
### Added
- Decode and translate COP0 BC0F/BC0T/BC0FL/BC0TL branches with correct branch-likely delay-slot handling.
- Added an explicit COP0 branch-condition signal to EE runtime, exposed for DMA/MMIO integration and included in state snapshots (snapshot version 3; v1/v2 remain loadable).
### Important limitation
- The branch-condition signal must be driven by the EE DMA controller integration. It defaults to false until that integration updates it; this release does not claim full DMAC STAT/PCR semantics.

## [0.18.0] - 2027-01-02
### Added
- Added 32-bit EE MMIO read/write callbacks to the EE runtime.
- Routed HomebrewSession DMAC channel/global register writes through the GraphicsBridge DMAC controller instead of per-channel manual shadow variables.
- Added DMAC MMIO channel register decoding for VIF0/VIF1/GIF/IPU/SIF/scratchpad channels and global D_CTRL/D_STAT/D_PCR windows.
- Added DMAC readback for CHCR/MADR/QWC/TADR/ASR and global control/status/priority registers.
- Added bus-error interrupt mask (BEIM) handling; bus-error status no longer asserts the line unless enabled.
- Added regression coverage for MMIO channel trigger/STR clear, bus-error masking, and invalid register rejection.

### Limitations
- DMAC transfer scheduling remains immediate and does not model cycle-accurate arbitration or channel priority.
- COP0 interrupt delivery and BC0 condition wiring are not yet connected to the DMAC interrupt line.
- Device-side implementations beyond the existing VIF1/GIF bridge remain incomplete.

### Validation (v0.18.0)
- Clean host Release configure/build with GCC 14.2.0 and warnings-as-errors.
- Header-level HomebrewSession compile check.
- Standalone DMAC MMIO smoke test covering GIF normal transfer, D_STAT completion, BEIM gating, and unknown-address rejection.
- HMSTH BIN recompile performed after build; coverage expected to remain unchanged because this release changes runtime MMIO, not the static instruction translator.

## v0.18.1 — EE INTC/COP0 interrupt line

- Added EE INTC_STAT (W1C) and INTC_MASK (write-one-to-toggle) MMIO handling in HomebrewSession.
- Connected the GraphicsBridge DMAC interrupt output to the EE INTC DMAC source (bit 7).
- Reflected enabled INTC pending state into COP0 Cause.IP2 (bit 10), and cleared it when INTC pending state is acknowledged or masked off.
- Added regression coverage for DMAC completion -> INTC -> COP0 Cause and INTC mask toggling.
- This remains a simplified event-level interrupt model, not cycle-accurate EE interrupt timing.

## v0.18.2 — EE interrupt acceptance predicate

- Added a testable interrupt-acceptance predicate using pending Cause.IP, Status.IM, EXL/ERL, and the existing EI/DI runtime gate.
- Added regression tests for masked and blocked interrupt cases.
- No claim of automatic exception vectoring or cycle-accurate interrupt scheduling.

## v0.18.5
- Correct EE interrupt gating: both Status.IE and Status.EIE are required, alongside a pending enabled interrupt line and clear EXL/ERL.
- Keep EI/DI mapped to the EIE master-enable bit only.
- Correct level-1 exception entry to set EXL without shifting Status low bits or corrupting ERL/KSU.
- Update COP0 interrupt regression tests and CLI version reporting.


## [0.19.0] - 2027-01-02

### Added
- Preserve candidate function-start provenance in FunctionInfo: entry point, executable-region start, direct-call target, and post-return heuristic.
- Add a regression test proving multiple discovery sources are retained independently.

### Safety
- Function discovery behavior and emitted function boundaries are unchanged. Provenance is diagnostic metadata, not proof that a candidate is a real function.

## v0.19.15

- Fixed persistent EE scheduler integration so registered recompiled guest functions are dispatched natively at their entry PCs instead of always interpreting their first instruction.
- Scheduler resumes at guest `$ra` after a native function returns and recognizes the configured return sentinel.
- Added a regression test for native function dispatch and return.
- Updated SDK CMake project version to 0.19.15.


## v0.19.16 — release validation and version synchronization

- Corrected stale release-validator version expectations so the validator checks the active SDK version rather than v0.19.13.
- Synchronized CMake, CLI, JNI bridge, and Kotlin runtime version identifiers to 0.19.16.
- No new PS2 hardware behavior is claimed by this maintenance release.
- Added an explicit header-only hardware surface compile smoke check to the release validation workflow (manual test source).


## v0.19.19 — transactional IOP IRX loading and validation hardening

- Made IRX module loading transactional: section mapping and relocation writes are staged in a private IOP RAM snapshot and committed only after all validation succeeds.
- Reject duplicate module names, including names discovered from `.iopmod`.
- Validate relocation table entry-size divisibility and symbol indices against the linked symbol table size (not merely the containing ELF file).
- Added a standalone regression harness proving failed relocation loads do not mutate IOP RAM or register a module.
- Synchronized the corrected IOP/IRX headers into the HMSTH Android project's vendored runtime.
- Updated SDK version metadata and release validation to 0.19.19.

This is a loader correctness improvement, not a claim of complete IOP execution or playable HMSTH.

## v0.19.19 — IRX relocation pairing correctness

- Validate ELF32 symbol and relocation entry sizes instead of silently substituting defaults for malformed metadata.
- Associate pending `R_MIPS_HI16` relocations with their symbol index and resolve only matching entries when the corresponding `R_MIPS_LO16` is encountered.
- Preserve pending HI16 entries for other symbols, supporting interleaved relocation sequences.
- Added/ran a focused transactional IRX loader regression check; full IRX init execution remains outside this change.


## v0.19.19 — IOP interpreter fault-safe stepping

- Reject unmapped or unaligned instruction fetches instead of decoding the `Read32` fallback value as a NOP.
- Preserve pending branch/delay-slot state when an instruction is unsupported, allowing a caller to handle or retry it without losing control flow.
- Reject unaligned LW/SW operations rather than silently returning zero or dropping writes.
- Added a standalone regression covering invalid fetch, unsupported delay-slot retry, and unaligned load behavior.

These changes harden the implemented R3000A subset; they do not constitute a complete IOP CPU or IRX module execution implementation.

## [0.19.32] - 2027-01-02

- Added a virtual ISO/BIN file backend to `EeIopHostAdapter` for upstream IOP `cdrom0:`/`cdrom:` paths.
- Connected Android's persistent `DiscSession` reader to the upstream IOP host adapter, allowing IOP host-file opens to resolve files from the mounted disc image rather than the host parent directory.
- Added adapter regression coverage for case-insensitive CD-ROM path parsing, ISO9660 `;1` suffix normalization, virtual file sizing, offset reads, and close.
- This is an IOP host-file bridge, not a claim of complete CDVD device command emulation or retail boot readiness.


## v0.19.33
- ISO9660 directory entries now retain their logical block address (LBA).
- Added bounded `ExtractFileRange` reads for previously indexed entries, avoiding a full ISO directory-tree walk for each file open/read.
- `DiscSession` builds a normalized, case-insensitive file index when the image opens and uses the stored extent for subsequent reads.
- Added cooked ISO and raw BIN range-read regression coverage, including exact extent and offset bytes.
