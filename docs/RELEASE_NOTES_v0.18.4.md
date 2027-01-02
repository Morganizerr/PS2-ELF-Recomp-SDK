# v0.18.4 — Scheduler-level EE interrupt polling

- HomebrewSession now polls `EeRuntime::TryAcceptInterrupt()` at the top of its EE instruction loop.
- Interrupt acceptance is deferred while a branch has a pending delay slot; the interrupt is reconsidered after the delay slot and branch target transition.
- Accepted interrupts redirect execution to the EE exception vector before the next instruction fetch and produce an INTC debug log entry.
- Added regression coverage for scheduler-driven vector execution.

## Verification

- Clean CMake Release build passed with GCC 14.2.0, C++20, and warnings-as-errors (tests and CLI disabled for this core build).
- A standalone host integration smoke test loaded the built-in demo ELF, asserted COP0 IP2/IM2, placed `addiu v0,zero,0x1234` at `0x80000180`, and verified that `StepFrame(1)` entered the vector, saved EPC `0x00100000`, set EXL, and executed the vector instruction.
- GoogleTest FetchContent configuration timed out in this environment. The regression source is included but the full suite is not claimed as passed.

## Scope and limitations

- This integrates the interpreter-based HomebrewSession scheduler. It does not preempt native generated functions or establish cycle-accurate interrupt timing.
- INTC/DMAC timing, all exception classes, TLB refill, and complete EE exception semantics remain outside this release's verified scope.
- No HMSTH gameplay or Android APK validation is claimed. Compiler translation logic did not change in this release, so previous HMSTH coverage metrics are unchanged and are not presented as a new recompilation result.
