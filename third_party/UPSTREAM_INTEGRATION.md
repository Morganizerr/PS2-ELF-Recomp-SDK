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
