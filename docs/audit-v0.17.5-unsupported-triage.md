# v0.17.5 — Unsupported instruction triage

This release adds two report-only views:

- `unsupported_subopcode_summary`: aggregates unsupported records by primary opcode, `rs`, and `funct`.
- `raw_encoding_frequency_summary`: lists up to 64 most frequent raw 32-bit encodings and their statically reachable counts.

These are diagnostic summaries only. They do not change instruction support, discard candidates, or classify any instruction as data. Repeated raw words can be embedded data, padding, or genuine repeated instructions; inspect their addresses, containing function, and control-flow context before changing the decoder.

The strict export readiness gate remains unchanged.
