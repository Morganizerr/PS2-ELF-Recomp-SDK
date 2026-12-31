# MIPS R5900 Static Recompiler

## Status
- **Implemented**: SPECIAL (ALU, shifts, variable shifts, 64-bit shifts, `MOVZ`/`MOVN`, `MULT`/`DIV`, `JR`/`JALR`, `SYSCALL`/`BREAK`), REGIMM (`BLTZ`/`BGEZ`/`BLTZL`/`BGEZL`/`BLTZAL`/`BGEZAL`/`BLTZALL`/`BGEZALL`), J/JAL, I-Type loads/stores (`LB`/`LBU`/`LH`/`LHU`/`LW`/`LWU`/`LD`/`LQ`/`SB`/`SH`/`SW`/`SD`/`SQ`/`LWL`/`LWR`/`SWL`/`SWR`/`LWC1`/`SWC1`), COP0 (`MFC0`/`MTC0`/`EI`/`DI`/`ERET`), COP1.S subset + `BC1*`, MMI (`PADD*`, `PSUB*`, `PMAXW`/`PMINW`, `PAND`/`POR`/`PXOR`/`PNOR`, `PCPYLD`/`PCPYUD`, `MULT1`/`DIV1`/`MFHI1`/`MFLO1`/`MTHI1`/`MTLO1`).
- **Delay Slots**: Conditional branches capture `_br_take = (<cond>)` *before* executing the delay slot. Branch-likely instructions execute the delay slot only when taken.
- **Unsupported Diagnostics**: Never emits silent `NOP`. Every unsupported instruction emits `ee.HandleUnsupported(pc, raw)` and records `{pc, raw, primary_opcode, category, reason}` (e.g., `COP2` `LQC2`/`SQC2`/`QMFC2`/`QMTC2`).
