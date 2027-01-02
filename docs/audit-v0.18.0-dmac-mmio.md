# v0.18.0 — EE DMAC MMIO integration audit

## Scope

This update routes EE 32-bit MMIO accesses for DMAC through the `DmaController` already owned by `GraphicsBridge`. `HomebrewSession` no longer keeps separate manual CH1/CH2 MADR/QWC/TADR shadow variables.

## Implemented

- EE runtime supports optional 32-bit MMIO reads and writes.
- DMAC MMIO read/write covers channel CHCR, MADR, QWC, TADR, ASR0/ASR1 and global D_CTRL, D_STAT, D_PCR.
- Channel STR writes trigger the existing normal or source-chain transfer path for supported modes.
- Completed transfers clear STR and set the channel completion status.
- D_STAT channel masks toggle on write-one; channel status clears on write-one.
- Bus-error interrupt assertion is gated by BEIM.
- GraphicsBridge supplies EE RAM `Read64` for source-chain tag traversal.

## Not implemented / not claimed

- Cycle-accurate DMAC arbitration and DPCR priority scheduling.
- Full PS2 DMAC stall, chopping, interleave, and device handshake behavior.
- EE INTC delivery, COP0 Cause/Status update, or BC0 condition wiring.
- Full transfer endpoints for IPU, SIF, and scratchpad DMA.
- HMSTH gameplay compatibility.

## Validation required

Build the host core with warnings-as-errors, run focused DMAC tests, then recompile the supplied HMSTH BIN and compare the unsupported report. A successful compiler build or ELF export is not proof of gameplay readiness.
