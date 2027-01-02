# v0.18.3 — EE interrupt exception entry

- Added `EeRuntime::TryAcceptInterrupt()` to perform interrupt exception entry when an enabled Cause.IP line is eligible.
- Saves EPC, preserves pending Cause.IP bits, sets EXL, clears branch/delay-slot state, and selects the normal or BEV bootstrap general exception vector.
- Added regression coverage for normal vector entry, BEV vector selection, and masked interrupt rejection.

## Scope and limitations

- The execution scheduler must call `TryAcceptInterrupt()` at an architectural instruction boundary; this change does not silently poll or preempt native generated functions.
- This does not claim cycle-accurate EE interrupt timing or full PS2 exception behavior.
- Delay-slot interrupt behavior still needs an explicit scheduler-level regression test using the runtime's actual branch execution path.
