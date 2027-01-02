# v0.18.7 — COP0 TLB instruction support

## Added
- Decode TLBR, TLBWI, TLBWR, and TLBP.
- Execute the four TLB operations in the EE interpreter.
- Emit native runtime helper calls for all four operations.
- Add a 48-entry software TLB table to EE state.
- Save and restore TLB state in snapshot version 4; continue loading versions 1–3 with an empty TLB.
- Add regression coverage for decoding, indexed read/write, probe hit/miss, snapshots, and native emission.

## HMSTH recompile
- Generated functions: 4,089
- Translated instructions: 363,095
- Unsupported instructions: 4,905
- Statically reachable unsupported: 2,199
- Export ready for porting: false

## Limitations
This release models COP0 TLB register operations and state. It does not yet implement complete EE virtual-to-physical translation in every memory access path, nor full TLB exception/refill behavior. Do not interpret this as complete MMU emulation.
