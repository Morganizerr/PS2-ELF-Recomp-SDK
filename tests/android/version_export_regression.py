from pathlib import Path
root = Path(__file__).resolve().parents[2]
bridge = (root / 'android/native/native_bridge.cpp').read_text()
gradle = (root / 'android/app/build.gradle.kts').read_text()
kotlin = (root / 'android/app/src/main/kotlin/com/ps2recomp/sdk/MainActivity.kt').read_text()
cli = (root / 'compiler/cli/src/main.cpp').read_text()
cmake = (root / 'CMakeLists.txt').read_text()
checks = {
    'JNI returns current SDK version': 'NewStringUTF("0.15.9 (arm64-v8a)")' in bridge,
    'JNI log version matches': 'JNI bridge ready v0.15.9' in bridge,
    'Gradle versionName matches': 'versionName = "0.15.9"' in gradle,
    'Android versionCode incremented': 'versionCode = 81' in gradle,
    'Kotlin fallback version matches': 'sdkVer: String = "0.15.9"' in kotlin,
    'CLI version matches': 'kSdkVersion = "0.15.9"' in cli,
    'CMake project version matches': 'VERSION 0.15.9' in cmake,
    'export namespace regex escapes closing brace': 'Regex("(?m)^\\\\}\\\\s*//\\\\s*namespace ps2_game\\\\s*$")' in kotlin,
}
for name, ok in checks.items():
    print(('PASS' if ok else 'FAIL') + ': ' + name)
if not all(checks.values()):
    raise SystemExit(1)
