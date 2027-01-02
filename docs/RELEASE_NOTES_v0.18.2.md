# PS2-ELF-Recomp-SDK v0.18.2

## EE interrupt-acceptance predicate

- Added `EeRuntime::HasAcceptableInterrupt()` to evaluate pending Cause.IP lines against Status.IM, the runtime interrupt-enable gate, and EXL/ERL state.
- The method is deliberately a predicate: it does not enter an exception handler or alter the PC. The execution scheduler still needs to perform precise exception entry at an instruction boundary.
- Added focused tests for global enable, per-line mask, EXL/ERL blocking, and EI/DI gate behavior.

## Scope and limitations

- This change does not claim cycle-accurate interrupt timing or automatic interrupt vectoring.
- BC0 condition semantics remain separate from the external interrupt-acceptance predicate.
- HMSTH instruction coverage is unchanged by this runtime-only update.
