# v0.17.6 — COP0/float data triage

The unsupported-instruction report now adds a conservative heuristic for words whose primary opcode and `rs` fields resemble COP0 CO format but whose complete 32-bit pattern also decodes as a plausible finite IEEE-754 single-precision value (absolute magnitude 0.01–1,000,000).

This specifically helps surface likely embedded float constants such as `0x42000000` (32.0) and `0x42400000` (48.0) in executable sections. These remain listed as unsupported candidates. The heuristic does not classify them as data, remove them from generated code, alter CFG reachability, or relax the export-readiness gate.

For HMSTH, the repeated `0x42000000` family was observed in a dense region around `0x002288D0`, with adjacent values matching float constants. That is evidence for data-table interpretation, not sufficient proof to omit the region from recompilation.
