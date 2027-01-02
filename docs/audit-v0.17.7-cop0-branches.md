# v0.17.7 — COP0 branch support

## Implemented
- Decoder recognition for BC0F, BC0T, BC0FL and BC0TL (`COP0`, `rs=8`).
- Relative target calculation and delay-slot metadata.
- Native recompiler branch condition generation.
- Interpreter scheduling, including branch-likely nullification semantics.
- EE runtime COP0 branch-condition signal with explicit setter/getter.
- Snapshot version 3 stores the signal; versions 1 and 2 remain loadable and initialize it to false.

## Limitation
The EE DMA controller is not yet wired to this signal. A system integration layer must update it from the EE DMAC condition derived from DMAC STAT/PCR. Until then, runtime execution of BC0 branches uses the default false condition unless the caller sets it. This is decoder/recompiler support, not complete hardware semantics.

## Validation
Host build uses CMake with `PS2SDK_WARNINGS_AS_ERRORS=ON`. Full unit tests and Android gameplay validation are separate gates and are not implied by a successful host build.
