from pathlib import Path

root = Path(__file__).resolve().parents[2]
bridge = (root / 'android/native/native_bridge.cpp').read_text()
kotlin = (root / 'android/app/src/main/kotlin/com/ps2recomp/sdk/MainActivity.kt').read_text()
cli = (root / 'compiler/cli/src/main.cpp').read_text()
cmake = (root / 'CMakeLists.txt').read_text()
recompiler = (root / 'compiler/recompiler/src/recompiler.cpp').read_text()
project_generator = (root / 'compiler/project/include/ps2sdk/project/project_generator.hpp').read_text()
version = "0.19.10"
checks = {
    'JNI reports current SDK version': f'JNI bridge ready v{version}' in bridge and f'{version} (arm64-v8a)' in bridge,
    'Kotlin export uses current SDK version': f'sdkVer: String = "{version}"' in kotlin,
    'CLI version matches': f'kSdkVersion = "{version}"' in cli,
    'CMake project version matches': f'VERSION {version}' in cmake,
    'Generated C++ banner matches': f'Static Recompiler v{version}' in recompiler,
    'Project generator metadata matches': '0.19.10' in project_generator and '0.19.3' not in project_generator,
    'Recompiler emits generated function registry': 'RegisterGeneratedFunctions' in recompiler,
    'CLI report records dispatch registration count': 'generated_dispatch_registration_count' in cli,
    'Kotlin export parses generated guest functions': 'RegisterGeneratedFunctions' in kotlin and 'extractGeneratedRegistry' in kotlin,
}
for name, ok in checks.items():
    print(('PASS' if ok else 'FAIL') + ': ' + name)
if not all(checks.values()):
    raise SystemExit(1)
