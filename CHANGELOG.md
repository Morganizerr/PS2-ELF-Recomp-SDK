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
