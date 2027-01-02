# PS2-ELF-Recomp-SDK v0.18.0

## EE DMAC MMIO integration

The EE runtime now exposes optional 32-bit MMIO read/write callbacks. `HomebrewSession` routes DMAC channel and global register accesses to the DMAC controller owned by `GraphicsBridge`, removing the separate manual CH1/CH2 register shadows.

### Included

- DMAC channel register MMIO for CHCR, MADR, QWC, TADR, ASR0 and ASR1.
- Global D_CTRL, D_STAT and D_PCR register read/write.
- Normal and source-chain start through CHCR STR/MOD.
- Channel completion status and STR clear after successful transfer.
- D_STAT write-one-to-clear status and write-one-to-toggle channel masks.
- Bus-error interrupt mask (BEIM) gating.
- Regression tests for channel MMIO, interrupt masking and invalid addresses.

### Validation performed

- Clean CMake Release configure and build with GCC 14.2.0 and warnings-as-errors.
- CLI reports version 0.18.0.
- HomebrewSession header compile check.
- Standalone DMAC MMIO smoke test passed.
- HMSTH BIN recompiled directly with 4,089 functions and 363,064 translated instructions.

### Remaining limitations

This is not a cycle-accurate DMAC. DPCR priority/arbitration, chopping/stall/interleave behavior, full IPU/SIF/scratchpad endpoints, EE INTC delivery, COP0 interrupt state and BC0 condition wiring are not complete. The update does not reduce static unsupported instruction counts and does not establish HMSTH gameplay readiness.
