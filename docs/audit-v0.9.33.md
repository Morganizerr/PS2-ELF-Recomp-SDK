# PS2-ELF-Recomp-SDK v0.9.33 — Recompiler and Dependency Audit

## Scope of this update

This is a correctness and observability milestone. It does not claim complete retail-game recompilation or compatibility.

## Changes

- Added `ps2recomp dependencies <iso|bin>` to inventory ISO9660 entries and classify candidate `.ELF`, `.IRX`, directories and other resources. Supports text output and `--json` / `--out`.
- The dependency inventory reports the `SYSTEM.CNF` BOOT2 path when available. It is deliberately labelled an inventory: file presence does not prove that a game loads the file or that a runtime dependency has been resolved.
- Removed fabricated LOADFILE success. The previous HLE path returned a synthetic module ID and zero status without loading an IRX into IOP memory. LOADFILE calls are now explicitly rejected and reported as unsupported; no fake module result is written and no completion semaphore is signalled.
- Unknown/unimplemented RPC services are no longer acknowledged with a fabricated zero response. Existing IOPHEAP, CDVD-init/status and PADMAN paths remain limited compatibility stubs and are not represented as complete implementations.
- SIF telemetry now records unsupported RPC summaries even when a call is not handled.
- Bumped SDK version to 0.9.33 and Android versionCode to 59.

## Important architecture clarification

`StaticRecompiler` currently emits C++ source that calls `EeRuntime` semantic helpers. When compiled with the Android NDK, that C++ becomes ARM64 machine code, but the generated functions still depend on the EE runtime state/helper layer. This is not yet a fully self-contained direct R5900-to-ARM64 translator and must not be described as one.

The Homebrew Lab's instruction counter measures its current runtime execution path; it is not proof that the generated C++ output was compiled or executed. Native recompilation needs its own generated-code build and differential validation pipeline.

## Remaining work

- Implement an actual IOP memory model and verified LOADFILE RPC ABI, including module relocation, start/stop, and error handling.
- Mount the disc as a guest-visible CDVD/FILEIO device and stream file bytes on guest requests.
- Expand IRX dependency resolution beyond filename inventory, including module imports/exports and load order.
- Validate all R5900/MIPS and R5900-specific instructions against a reference interpreter and generated-code execution.
- Build and execute generated C++ through Android NDK as part of an automated per-game export pipeline.
- Complete VU1/VIF/GIF/GS, SPU2, controller and synchronization semantics as required by each game's dependency report.

## Validation status

Host CMake build and CLI smoke tests are required for this source update. Android Gradle/NDK and device validation are separate and are not claimed unless run in the build environment.
