# Current Limitations — v0.13.0

1. **Not a general PS2 emulator.** Homebrew Lab is a validation harness for selected runtime and recompilation stages.
2. **Native code generation is incomplete.** The current C++ backend emits functions that call `EeRuntime` semantic helpers. Compiling that C++ for ARM64 does not make it a direct/self-contained R5900-to-ARM64 translator.
3. **IRX loading is incomplete.** The IOP loader maps ELF32 MIPS `ET_EXEC` PT_LOAD segments only. Typical relocatable IRX `ET_REL` section allocation, MIPS relocation types, import/export resolution, dependency ordering and module init/stop are not implemented.
4. **LOADFILE is unsupported.** The RPC router rejects it explicitly rather than returning a fabricated module ID or success code.
5. **PS2 service coverage is partial.** EE, IOP, DMA, SIF, CDVD, VIF, GIF, GS, VU and SPU2 support only selected behavior; complete hardware semantics and timing are not claimed.
6. **IOP interpreter is a subset.** Common branch delay slots are modeled, but exceptions, interrupts, load/store faults, full R3000A instruction coverage and precise timing are not complete.
7. **Graphics/audio integration is incomplete.** The GS software path and Vulkan staging/probe do not constitute a complete GPU renderer. SPU2 mixing is not proof of Android audio output.
8. **Android build is unverified in this package audit.** A configured GitHub Actions workflow is not the same as a successful APK build or device test.
9. **No retail-game compatibility claim.** Successful analysis, code generation, or Homebrew Lab execution does not prove that a commercial PS2 game has been ported.


## v0.13.0 CFG caveat

The CFG report now exposes unresolved indirect calls/jumps and unmapped targets. A zero reachable-trap count still means only that the current static seeds and modeled control-flow edges did not reach an unsupported marker; it is not a complete proof of game compatibility.
