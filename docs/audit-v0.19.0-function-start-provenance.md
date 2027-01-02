# Audit v0.19.0: Function-start provenance

## Motivation

The function analyzer currently discovers candidate starts from the ELF entry point, the beginning of an executable region, symbol hints, direct JAL targets, and the instruction immediately after a return plus delay slot. These sources are not equally strong evidence.

## Change

`FunctionInfo` now preserves four independent booleans: `from_entry_point`, `from_region_start`, `from_direct_call`, and `from_post_return_heuristic`. `from_symbol` remains available. Multiple flags may be true for one candidate.

## Non-goals

No candidate is removed, no instruction is reclassified, no CFG edge is changed, and no generated code semantics are changed. The flags do not prove that a candidate is a true function.

## Next audit

Use these provenance fields when producing a detailed function inventory. Prioritize heuristic-only starts with no direct call or symbol evidence, then inspect their predecessor return, executable bytes, CFG reachability, and call references. Never suppress unsupported records based on provenance alone.
