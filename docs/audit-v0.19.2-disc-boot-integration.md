# v0.19.2 — direct ISO/BIN to BOOT2 integration

## Scope

The generated Android template previously required a standalone BOOT ELF. The template now exposes a direct disc-image path that uses the existing CDVD ISO9660 extractor.

## Flow

1. Android document picker copies the selected ISO/raw BIN into app cache.
2. JNI calls `Iso9660Extractor::ReadSystemCnf`.
3. The parsed `BOOT2` path is extracted with `ExtractFile`.
4. The extracted ELF is analyzed with `ElfAnalyzer::AnalyzeBuffer`.
5. `LoadElfImage` validates PT_LOAD ranges, requires the entry point to lie inside an executable load segment, copies file-backed bytes and clears BSS.
6. The existing one-shot generated entry dispatch can be invoked.

## Safety / correctness

- The existing 128 MiB read cap applies to standalone ELF loading; disc extraction follows the extractor's own extent checks and allocates the BOOT2 file size from ISO metadata.
- No CUE parsing was added. Select the raw BIN directly; supported raw sector layouts are handled by `Iso9660Extractor`.
- A failed SYSTEM.CNF, BOOT2 extraction, ELF analysis or PT_LOAD validation returns an error without claiming successful boot.
- Runtime is reset before loading the newly selected disc image. Generated function registration survives `EeRuntime::Reset` because it is stored in the dispatch table.

## Explicit limitations

This change does not implement the PS2 BIOS boot sequence, IOP boot, IRX ET_REL relocation, CDVD command protocol, persistent EE execution scheduling, complete device MMIO, VU microprogram execution, full GS rendering, or Android audio. The Run action remains a one-shot generated entry-function dispatch smoke test. No APK or retail gameplay test is claimed.
