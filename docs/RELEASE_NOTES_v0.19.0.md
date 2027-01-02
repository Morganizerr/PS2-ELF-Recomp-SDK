# PS2 ELF Recomp SDK v0.19.0

## Function-start provenance

FunctionAnalyzer now records why each candidate function start was discovered: executable-region start, ELF entry point, direct JAL target, and post-return heuristic. Multiple reasons can apply to one address.

This is intentionally an observability release. It does not change function discovery, remove candidates, change generated C++, or reduce unsupported instruction counts. The metadata gives later audits enough evidence to distinguish directly referenced functions from heuristic-only candidates without silently changing coverage.

## HMSTH baseline

The v0.18.9 recompilation baseline remains 4,089 generated function candidates, 363,095 translated instructions, 4,905 unsupported instructions, and 2,199 statically reachable unsupported instructions. Export readiness remains false. v0.19.0 must be rebuilt and rerun before publishing new measurements.

## Verified HMSTH run

The v0.19.0 CLI rebuilt from source and recompiled the supplied BIN. Result: 4,089 generated function candidates, 363,095 translated instructions, 4,905 unsupported, and 2,199 statically reachable unsupported. Candidate provenance counters (overlapping): entry point 1, region start 1, direct call target 2,108, post-return heuristic 2,602, symbol 0. `export_ready_for_porting` remains false.
