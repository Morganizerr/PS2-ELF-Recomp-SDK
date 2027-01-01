# COP0 exception/ERET integration audit (work in progress)

## Implemented

- Exception entry now records the architectural branch-delay indicator (`Cause.BD`) when an exception is raised while executing a delay-slot instruction.
- `EPC` is set to the branch instruction address for delay-slot exceptions and to the faulting instruction address otherwise.
- `Cause.ExcCode` is updated while preserving the pending-interrupt field.
- Exception entry sets `Status.EXL`, disables the runtime interrupt-enable latch, and clears pending branch/delay-slot state.
- `ERET` now gives `Status.ERL` precedence, returns through `ErrorEPC` and clears ERL; otherwise it returns through EPC and clears EXL.
- Added regression coverage for delay-slot BREAK, EPC/BD/EXL state, ERET from EXL, and ERET from ERL.

## Validation

- GCC 14.2 C++20 Release build with warnings-as-errors: PASS.
- Standalone COP0 regression executable: PASS.
- Standalone extended MMI regression executable: PASS.
- Full GoogleTest suite: NOT RUN; the configured environment does not provide the expected `GTest::gtest_main` target.

## Remaining COP0 work

- TLB operations and R5900-specific privileged behavior are not implemented by this change.
- Interrupt exception delivery, vector selection, BEV/EBase behavior, and precise asynchronous interrupt timing remain incomplete.
- This is not a claim of complete COP0 compatibility or retail-game correctness.
