# Upstream source integration inventory

This directory contains selected upstream implementation sources supplied for this SDK integration. Upstream files are retained in their own namespaces/directories to preserve provenance and their original build assumptions. They are not all compiled into the SDK yet; source import is not the same as semantic integration.

## Imported source

- `upstream/ps2recomp/ps2xRecomp`: GPL-3.0 recompiler, R5900 decoder/translators (SPECIAL, REGIMM, MMI, COP0, VU), control-flow analysis, code emitters, ELF parser, and tests/build metadata.
- `upstream/ps2recomp/ps2xRuntime`: GPL-3.0 runtime sources including EE/runtime interfaces, VU1, GS, audio, memory, scheduler, host backend and kernel support.
- `upstream/ps2recomp/ps2xIOP`: GPL-3.0 IOP CPU, memory, kernel, module loading, imports, RPC, SPU2 and service sources.
- `upstream/pcsx2`: selected GPL-3.0 R5900 opcode implementation/tables, MMI, COP0, VU operations and VU interpreter sources. These provide implementation material for later adaptation; PCSX2-wide dependencies prevent treating these files as standalone SDK objects.
- `upstream/armsx2`: selected GPL-3.0 ARM64 GS vector headers and VU AOT runner sources. These are platform-specific references and need integration against SDK runtime interfaces.
- `upstream/hmawl`: GPL-3.0 disc extraction utility source and its upstream license. Kept as a tool reference, not linked into the runtime.

## Not imported as runtime code

- Ghidra: analysis tool, not a runtime dependency. Its use is optional for ELF reverse engineering and symbol recovery.
- HMAWL and Ultraman Nexus game-specific generated projects: game-specific assets/configuration are not suitable for the generic SDK runtime. Their generic architecture can be studied separately; no game data is bundled.
- Full PCSX2/ARMSX2 desktop frontends, Qt, SDL, libretro and platform-specific emulator application layers: not appropriate for the Android static-recompiler core.

## Integration status

The source files above are vendored, with upstream licenses retained. They are not yet wired into the SDK build graph or adapted to the SDK's public types. Do not claim that their functionality is active in exported games until adapters are implemented and differential tests pass. The next engineering stages are: (1) adapt decoder/translators and add opcode differential tests; (2) adapt control-flow and emitters; (3) integrate runtime subsystems behind SDK interfaces; (4) port ARM64-specific optimizations only after correctness tests; (5) validate export and Android builds.

## Licensing

The SDK distribution is relicensed under GPL-3.0-or-later for this combined distribution. Preserve the individual upstream copyright notices and license files in each imported subtree. Review all nested third-party licenses before redistribution; this inventory does not replace that review.

## v0.15.1 active adaptation

The SDK's native R5900 decoder now maps the additional MMI0/MMI1/MMI2/MMI3 sub-functions against the vendored PS2Recomp `instructions.h` field definitions, cross-checked with the vendored PCSX2 R5900 opcode inventory. The adaptation is implemented in `compiler/mips/src/r5900_decoder.cpp` and exposed through SDK opcode identities/disassembly. This is decoder/analyzer integration only: an opcode being recognized does not mean its semantic lowering/runtime implementation is complete. Unsupported semantic lowering must remain visible rather than silently emitting a no-op.


## v0.16.0 active semantic adapter

- **PS2Recomp + PCSX2 R5900 reference:** the SDK now decodes SPECIAL funct `0x28`/`0x29` as MFSA/MTSA. The mapping is cross-checked against `ps2recomp/ps2xRecomp/include/ps2recomp/instructions.h`, `special_translator.cpp`, and PCSX2 `R5900OpcodeImpl.cpp`.
- **SDK compiler path:** `R5900Decoder` produces `Opcode::Mfsa` / `Opcode::Mtsa`; `StaticRecompiler::TranslateInstruction` emits calls to the SDK EE runtime; these instructions no longer fall through to the generic unsupported handler.
- **SDK runtime path:** `EeRuntime::StepInterpreter` implements both operations. SA writes are masked to the 7-bit register width (`0x7F`), and MFSA writes the current SA value to the destination GPR.
- **Android inclusion:** Android native CMake already builds the same `ps2sdk_mips`, `ps2sdk_recompiler`, and `ps2sdk_ee` targets from the SDK root, so these adapted semantics are part of the native library linked into the APK, rather than a detached reference-only file.
- **Validation:** host Release build passes with GCC 14.2 and `-Werror`; a direct runtime smoke test confirms MTSA masks `0xFFFFFFFF` to `0x7F` and MFSA reads it back. Source-level Android version/export regression checks pass. Full GoogleTest and Android NDK builds were not run in this environment.

This is a verified, narrow end-to-end adapter. It is not evidence that every vendored PCSX2/ARMSX2/PS2Recomp subsystem is integrated.

## v0.16.1 active MMI lowering adapter

- The SDK recompiler previously had interpreter semantics for the MMI multiply/divide pipeline family but omitted those opcodes from its generated-code fallback list. Static exports therefore emitted `HandleUnsupported` despite `EeRuntime::StepInterpreter` implementing the operations.
- The generated C++ path now dispatches PMADDW, PMSUBW, PMULTW, PDIVW, PMADDH, PHMADH, PMSUBH, PHMSBH, PMULTH, PDIVBW, PMADDUW, PMULTUW and PDIVUW through `EeRuntime::StepInterpreter`.
- A regression test checks all 13 opcodes produce the interpreter dispatch call. The runtime arithmetic itself is reused, not reimplemented in this change.
- PMFHL modes LW/UW/SLW/LH/SH and PMTHL.LW are now adapted into the EE runtime in v0.16.2 using the vendored PS2Recomp reference behavior as a cross-check. Other MMI encodings remain subject to individual verification; this does not claim complete MMI support.
