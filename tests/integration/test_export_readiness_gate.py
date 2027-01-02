#!/usr/bin/env python3
"""Regression: analyzed functions must not be confused with emitted wrappers."""
import json
import pathlib
import subprocess
import sys
import tempfile

cli = pathlib.Path(sys.argv[1]).resolve()
disc = pathlib.Path(sys.argv[2]).resolve()
with tempfile.TemporaryDirectory() as td:
    out = pathlib.Path(td) / "game.cpp"
    report = pathlib.Path(td) / "report.json"
    proc = subprocess.run([str(cli), "recompile", str(disc), "--out", str(out), "--report", str(report)], check=False)
    if proc.returncode != 0:
        raise SystemExit(f"recompile failed: {proc.returncode}")
    data = json.loads(report.read_text())
    assert data["generated_region_wrappers"] == data["generated_region_count"]
    assert data["function_emission_complete"] == (data["generated_region_wrappers"] >= data["functions_analyzed"])
    assert data["export_ready_for_porting"] == (data["unsupported_instructions"] == 0 and data["function_emission_complete"])
    assert data["unsupported_reachable_from_function_entry"] + data["unsupported_not_statically_reachable"] == data["unsupported_instructions"]
    if data["unsupported"]:
        required = {"pc", "raw", "opcode", "category", "reason", "confidence", "source_region", "function", "count", "reachable_from_function_entry"}
        required.update({"suspected_embedded_data", "data_heuristic_reason"})
        assert required.issubset(data["unsupported"][0]), "unsupported records must retain code-confidence, ownership, and heuristic metadata"
        assert isinstance(data["suspected_embedded_data_heuristic_count"], int)
        assert data["suspected_embedded_data_heuristic_count"] == sum(1 for item in data["unsupported"] if item["suspected_embedded_data"])
        assert "never silently excluded" in data["embedded_data_heuristic_note"]
        assert data["unsupported"][0]["confidence"] in {"confirmed_code", "probable_code", "unknown_region", "data_excluded"}
    if data["functions_analyzed"] > data["generated_region_wrappers"]:
        strict = subprocess.run([str(cli), "recompile", str(disc), "--out", str(out), "--require-complete"], check=False)
        assert strict.returncode != 0, "strict mode accepted partial function emission"
print("PASS: readiness gate, unsupported provenance, and embedded-data heuristic metadata are valid")
