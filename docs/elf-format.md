# PS2 ELF32 Format & Analyzer

- **Implemented**: ELF32 little-endian (`EM_MIPS`) validation, `PT_LOAD` / `PF_X` segment extraction, section header parsing (`shstrtab`), symbol tables (`SHT_SYMTAB`/`SHT_DYNSYM`), relocations (`SHT_REL`/`SHT_RELA`), branch/JAL target discovery, text and JSON report export.
- **Implemented (CDVD)**: Zero-copy streaming ISO9660 directory traversal and `SYSTEM.CNF` `BOOT2` extraction (`Iso9660Extractor`).
- **Partially Implemented**: Heuristic function boundary recovery beyond entry points, `STT_FUNC` symbols, and `JAL` targets.
