# v0.16.4 export-template synchronization audit

## Defect found in v0.16.3

The embedded `android/app/src/main/assets/native_port_template.zip` was not synchronized with the current SDK source tree. In particular, the exported EE runtime and R5900 decoder were older than the versions compiled into the main SDK. As a result, a game project exported by the Android app could compile an older semantic implementation than the SDK that generated it.

The template also carried a `PS2SDK-LICENSE-MIT.txt` notice even though this SDK distribution is GPL-3.0. That notice was inconsistent with the root license and was removed.

## Fixes

- Rebuilt the embedded template from the current SDK-owned runtime/compiler source tree for common, EE, VU0, VU1, CDVD, DMA, IOP, VIF, GIF, GS, SPU2, SIF, Homebrew Lab, ELF, MIPS, Vulkan interface and profiler paths.
- Preserved the generated Android/Gradle/CMake project structure and replaced the template license with the GPL-3.0 license text.
- Added `tests/android/export_template_smoke.py`. It verifies every mirrored source file byte-for-byte against the SDK source, checks license presence/absence, extracts the template, creates a synthetic generated region, builds the exported host project, and runs the smoke executable.
- Added the template smoke test and version metadata check to the GitHub Tests workflow.
- Fixed a stale test API call (`Snapshot()` -> `SaveState(false)`) and corrected the PMTHL pipeline preservation expectations to check both pipeline-1 registers.

## Verification

- Core Release build with GCC 14.2, C++20 and warnings-as-errors: PASS.
- CLI `ps2sdk --version` and `ps2recomp --version`: PASS, both report 0.16.4.
- GoogleTest suite: 89/89 PASS.
- Embedded export source consistency: PASS.
- Synthetic exported host project configure/build/run: PASS.
- Android version metadata regression: 8/8 PASS.
- Android NDK/Gradle build: not run in this environment; GitHub Actions remains the required APK build verification.

## Compatibility boundary

This change fixes export-source drift; it does not make the SDK a complete PS2 emulator or prove retail-game playability. Generated game regions still use the current EE runtime semantics and selected fallback paths. Full EE/COP0, VU0/VU1, IOP, CDVD, DMA/SIF/VIF/GIF/GS, SPU2, hardware timing and retail game boot compatibility remain partial and require further implementation and game-level testing.
