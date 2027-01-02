# HMSTH export-readiness audit — v0.16.9

## Input

- Disc: `Harvest Moon - Save the Homeland.bin`
- Companion CUE: `Harvest Moon - Save the Homeland.cue`
- Detected format: ISO9660 on raw MODE2/2352 BIN sectors
- SYSTEM.CNF BOOT2: `cdrom0:\\SLUS_202.51;1`
- Extracted BOOT2 ELF size: 1,472,560 bytes

## Baseline v0.16.8 measurement

The v0.16.8 host CLI successfully parsed the disc and generated C++ from BOOT2:

- Functions analyzed by the analysis database: 4,089
- Generated region wrappers: 1
- Instructions translated: 359,777
- Unsupported instructions: 8,223 (all reported as confirmed code)
- Port-ready: no

The critical issue is that `functions_analyzed` and generated wrapper count were not equivalent. The generator emits one `region_<address>` wrapper for an executable region while reporting thousands of analyzed functions. A zero-unsupported-only readiness check could therefore incorrectly mark a partial export ready.

## v0.16.9 changes

- JSON reports expose `function_emission_complete`.
- `export_ready_for_porting` now requires both zero unsupported instructions and complete function emission.
- Strict `--require-complete` now fails when the analysis function count exceeds generated region wrappers, as well as when unsupported instructions remain.
- Project metadata uses `generated_region_wrappers`, avoiding the misleading `functions_compiled` label.

## Remaining work

This release intentionally does not claim complete function-level code generation. The next major recompiler task is to emit callable C++ bodies for the discovered function database, preserve call/return semantics and inter-function control flow, and then reduce the 8,223 unsupported instruction sites by validated opcode family implementations. COP0/COP2/MMI instructions must not be silently converted to NOPs.
