# PS2-ELF-Recomp-SDK v0.6.0 Implementation Status

| Milestone | Scope | Status | Verification |
|-----------|-------|--------|--------------|
| M1 | Audit & dependency map (`docs/audit-v0.5.1.md`) | Completed | Documented |
| M2 | ELF32 & ISO9660 engine | Completed | Unit tests passed |
| M3 | R5900 decoder & advanced CFG/function analyzer | Completed | `AnalysisV060Test` passed |
| M4 | Typed IR, O0/O1/O2 passes, static recompiler | Completed | `IrOptimizerV060Test` + diff tests passed |
| M5 | EE runtime + `SaveState`/`LoadState` | Completed | `EeRuntimeV060Test` passed |
| M6 | VU0/VU1 flags/math/micro + IOP R3000A interpreter | Completed | `VuV060Test` + `IopV060Test` passed |
| M7 | DMA, SIF, VIF decoder, GIF decoder | Completed | `VifDmaSifGifV060Test` passed |
| M8 | GS zbuf/scissor/alpha/blend + Vulkan staging scene | Completed | `GsVulkanV060Test` + `benchmark` PASS |
| M9 | SPU2 ADPCM decoder + ADSR + stereo mixer | Completed | `Spu2V060Test` passed |
| M10 | Android ARM64 JNI & version sync (UI preserved) | Synced (v0.6.0) | Static verified; APK built via GitHub Actions |
| M11 | Per-game project generator + CLI v0.6.0 | Completed | `ProjectGeneratorV060Test` + CLI smoke tests passed |
| M12 | Automated test suite, docs, release archive | Completed | 28/28 tests passed, 0 warnings (`-Werror`) |
