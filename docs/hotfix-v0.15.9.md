# v0.15.9 Android version/export hotfix

## Fixes
- `nativeGetSdkVersion()` now returns `0.15.9 (arm64-v8a)`; v0.15.8 incorrectly returned `0.14.3`.
- Android Gradle `versionCode` incremented to 81 and `versionName` synchronized to 0.15.9.
- CMake, CLI, Kotlin fallback, JNI log, generated-project metadata and report labels synchronized to 0.15.9.
- The Kotlin ZIP-export namespace regex is kept correctly escaped (`\\}` in Kotlin source). The screenshot's regex syntax error corresponds to an older installed APK; v0.15.8 source already contained the escaped expression.

## Validation
- `tests/android/version_export_regression.py`: 8 checks passed.
- Linux Release CMake build with GCC 14.2 and warnings-as-errors: passed.
- `ps2sdk --version` and `ps2recomp --version`: both report 0.15.9.
- Android APK build and on-device export were not run in this environment; use the GitHub Actions Android workflow and verify ZIP export on device.
