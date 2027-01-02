# PS2-ELF-Recomp-SDK porting status

SDK version: **0.19.6**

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


## v0.19.6 Android build correction

The GitHub Actions failure was traced to `find_library(vulkan)` running with `ANDROID_PLATFORM=android-23`. The Vulkan NDK loader stub is available from API 24. The app `minSdk` is now 24, and CMake includes an explicit API-level guard. This addresses the reported CMake configure failure; a fresh GitHub Actions run is still required to verify the complete Android build and APK.


## Current SDK version

SDK version: **0.19.6**. Android minimum API is 24 to satisfy the NDK Vulkan loader link. The reported CMake configure error is addressed in source; complete Android CI success remains pending.
