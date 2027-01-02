# Release validation — v0.19.16

## Scope

This is a release metadata and compile-surface maintenance update. It does not claim that the PS2 hardware runtime is complete or that HMSTH is playable.

## Checks

- SDK version identifiers synchronized across CMake, CLI, JNI and Kotlin.
- Release validator updated to check the active SDK version.
- Hardware header surface smoke source covers DMAC, SIF, IOP/IRX, VIF, GIF, GS, SPU2 and VU1 public headers.
- Host SDK build and the manual hardware-header smoke compile are required before packaging.

## Known limitations

The hardware interfaces are at different implementation maturity levels. Header compilation is not equivalent to device emulation. Full IOP/IRX execution, CDVD behavior, DMA integration, VIF/GIF/GS rendering, VU microprogram execution, SPU2 timing and Android device validation remain separate requirements.
