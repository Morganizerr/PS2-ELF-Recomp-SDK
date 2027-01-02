# PS2 ELF Recomp SDK v0.18.9

## Focus

This release adds a second-stage diagnostic for suspicious unsupported-instruction clusters. The new `tools/audit_function_boundaries.py` examines unsupported report records grouped by emitted function and reports address spans, reachable record counts, repeated raw encodings, large address gaps, and reserved SPECIAL candidates.

## HMSTH findings

The v0.18.8 report's two largest reserved-SPECIAL clusters remain the priority:

- `func_002251b0`: 1,065 reserved-SPECIAL candidates, 413 marked statically reachable.
- `func_00224724`: 41 reserved-SPECIAL candidates, all 41 marked statically reachable.

The generated C++ around `func_00224724` shows a short all-NOP prefix followed by control-flow into code-like words, while `func_002251b0` contains long repetitive patterns mixed with ordinary loads and branches. These observations justify manual review of code/data boundaries and CFG recovery, but do not prove that the words are embedded data or that the function boundaries are wrong.

## Safety of metrics

The new diagnostic does not classify any candidate as confirmed data, suppress unsupported entries, change instruction semantics, or modify export readiness. Candidate density is calculated only over unsupported report records and must not be interpreted as density over all instructions.

## Remaining status

The v0.18.8 HMSTH measured totals remain the baseline until a new recompilation is performed: 4,089 generated functions, 363,095 translated instructions, 4,905 unsupported, 2,199 statically reachable unsupported. `export_ready_for_porting` remains false. This release is an analysis improvement, not a claim of playable Android output.
