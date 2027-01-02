# PS2-ELF-Recomp-SDK v0.18.8

## Focus: conservative unsupported SPECIAL triage

The HMSTH v0.18.7 report contains 454 statically reachable unsupported SPECIAL
encodings, heavily clustered in two generated function regions. Many use SPECIAL
function values that are reserved in the current decoder table. This is evidence
for a possible embedded-data or function-boundary issue, not proof that the words
are data.

This release adds `tools/audit_unsupported_clusters.py`, which groups these
encodings by function and records their PCs, raw words, reachability and function
histograms in an augmented JSON report. It does not suppress unsupported entries,
change reachability, or mark the export ready. This conservative behavior avoids
falsely reducing the unsupported count.

No new SPECIAL instruction semantics are claimed in this release. Reserved
encodings must not be translated as valid instructions without authoritative
R5900 evidence and tests.
