#!/usr/bin/env python3
"""Fail-fast checks for SDK version and Android Gradle project completeness."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.19.19"
checks = []

def require(label: str, condition: bool) -> None:
    checks.append((label, bool(condition)))

cmake = (ROOT / "CMakeLists.txt").read_text()
cli = (ROOT / "compiler/cli/src/main.cpp").read_text()
bridge = (ROOT / "android/native/native_bridge.cpp").read_text()
kotlin = (ROOT / "android/app/src/main/kotlin/com/ps2recomp/sdk/MainActivity.kt").read_text()
app_gradle = ROOT / "android/app/build.gradle.kts"
root_gradle = ROOT / "android/build.gradle.kts"
manifest = (ROOT / "android/app/src/main/AndroidManifest.xml").read_text()

require("CMake project version", f"VERSION {VERSION}" in cmake)
require("CLI version", f'kSdkVersion = "{VERSION}"' in cli)
require("JNI version", f'{VERSION} (arm64-v8a)' in bridge)
require("Kotlin version", f'sdkVer: String = "{VERSION}"' in kotlin)
require("Root Gradle plugin file", root_gradle.is_file())
require("App Gradle build file", app_gradle.is_file())
require("Manifest theme resource", "@style/Theme.PS2RecompSDK" in manifest and
        (ROOT / "android/app/src/main/res/values/styles.xml").is_file())
require("Native CMake project", (ROOT / "android/native/CMakeLists.txt").is_file())
require("Native bridge source", (ROOT / "android/native/native_bridge.cpp").is_file())
require("AppCompat dependency", "androidx.appcompat:appcompat" in app_gradle.read_text())
require("ARM64 ABI filter", '"arm64-v8a"' in app_gradle.read_text())
require("Android Vulkan minimum API", "minSdk = 24" in app_gradle.read_text() and "find_library(vulkan-lib vulkan REQUIRED)" in (ROOT / "android/native/CMakeLists.txt").read_text())
require("SDK native source root", (ROOT / "runtime/ee/src/ee_runtime.cpp").is_file())

failed = False
for label, ok in checks:
    print(f"{'PASS' if ok else 'FAIL'}: {label}")
    failed |= not ok
print(f"\n{sum(ok for _, ok in checks)}/{len(checks)} checks passed")
sys.exit(1 if failed else 0)
