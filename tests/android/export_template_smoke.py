#!/usr/bin/env python3
"""Verify that the embedded native-port export carries current SDK sources and builds."""
from pathlib import Path
from zipfile import ZipFile
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEMPLATE = ROOT / "android/app/src/main/assets/native_port_template.zip"
MIRRORED_ROOTS = [
    "runtime/common", "runtime/ee", "runtime/vu0", "runtime/vu1", "runtime/cdvd",
    "runtime/dma", "runtime/iop", "runtime/vif", "runtime/gif", "runtime/gs",
    "runtime/spu2", "runtime/sif", "runtime/homelab", "compiler/elf", "compiler/mips",
    "graphics/vulkan", "tools/profiler",
]

with ZipFile(TEMPLATE) as archive:
    names = set(archive.namelist())
    prefix = "app/src/main/cpp/ps2sdk_runtime/"
    missing = []
    stale = []
    for rel_root in MIRRORED_ROOTS:
        for source in (ROOT / rel_root).rglob("*"):
            if not source.is_file():
                continue
            rel = source.relative_to(ROOT).as_posix()
            arc = prefix + rel
            if arc not in names:
                missing.append(rel)
            elif archive.read(arc) != source.read_bytes():
                stale.append(rel)
    if "PS2SDK-LICENSE-GPL-3.0.txt" not in names:
        missing.append("PS2SDK-LICENSE-GPL-3.0.txt")
    if "PS2SDK-LICENSE-MIT.txt" in names:
        stale.append("obsolete PS2SDK-LICENSE-MIT.txt")
    if missing or stale:
        raise SystemExit(f"Template mismatch: missing={missing}, stale={stale}")

with tempfile.TemporaryDirectory(prefix="ps2sdk-export-smoke-") as tmp:
    tmp = Path(tmp)
    with ZipFile(TEMPLATE) as archive:
        archive.extractall(tmp)
    cpp = tmp / "app/src/main/cpp"
    generated = cpp / "generated"
    (generated / "regions").mkdir(parents=True)
    (generated / "include").mkdir(parents=True)
    (generated / "regions/region_100000.cpp").write_text(
        '#include "ps2sdk/ee/ee_runtime.hpp"\n'
        'namespace ps2_game { void region_100000(ps2sdk::ee::EeRuntime& ee) '
        '{ ee.StepInterpreter(0x00100000u, 0x2408002Au); } }\n'
    )
    (generated / "include/regions.hpp").write_text(
        '#pragma once\n#include "ps2sdk/ee/ee_runtime.hpp"\n'
        'namespace ps2_game { void region_100000(ps2sdk::ee::EeRuntime& ee); '
        'void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee); }\n'
    )
    (generated / "registry.cpp").write_text(
        '#include "regions.hpp"\n'
        'namespace ps2_game { void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee) '
        '{ ee.RegisterFunction(0x00100000u, region_100000); } }\n'
    )
    (generated / "include/game_config.hpp").write_text(
        '#pragma once\n#include <cstddef>\n#include <cstdint>\n'
        'namespace ps2_game::config { inline constexpr const char* kGameTitle="ExportSmoke"; '
        'inline constexpr std::size_t kRegionFunctionCount=1; '
        'inline constexpr std::uint64_t kTranslatedInstructions=1; '
        'inline constexpr std::uint64_t kUnsupportedInstructions=0; }\n'
    )
    build = tmp / "build"
    subprocess.run(["cmake", "-S", str(cpp), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", str(build), "--parallel", "2"], check=True)
    result = subprocess.run([str(build / "ps2nativeport_host")], check=True, text=True, capture_output=True)
    if ("ExportSmoke" not in result.stdout or "Guest functions: 1" not in result.stdout or
            "Registered EE dispatch entries: 1" not in result.stdout or
            "PASS: generated dispatch and ELF PT_LOAD/BSS loader executed" not in result.stdout):
        raise SystemExit(f"Unexpected smoke output: {result.stdout}")
print("PASS: embedded export sources match SDK; generated host project compiles and runs")
