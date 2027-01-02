# Build validation — v0.19.3

## Passed

- `tools/validate_sdk_release.py`: 12/12 checks passed.
- `tests/android/version_export_regression.py`: 8/8 checks passed.
- Clang 17 Debug CMake build with `PS2SDK_WARNINGS_AS_ERRORS=ON`: `ps2recomp` target passed.
- Clang 17 Debug CMake build with `PS2SDK_WARNINGS_AS_ERRORS=ON`: `ps2sdk` target passed.
- Both CLI executables report `ps2recomp 0.19.3`.
- Direct BIN recompilation of the supplied HMSTH image passed: BOOT2 `SLUS_202.51`, 4,089 functions, 363,095 translated instructions and 4,905 unsupported occurrences.
- SDK archive integrity checked with `unzip -t`.

## Not passed / not run

- GCC 14 Release build did not complete within the available execution window; it reached CLI compilation without reporting a source error before timeout.
- Clang 17 Release build did not complete within the available execution window; core libraries built and the CLI compile was still in progress at timeout.
- GoogleTest suite was not run in this environment.
- Android Gradle/NDK APK build was not run because Android SDK/NDK and Gradle are not installed in this environment. GitHub Actions is configured to perform this build.
- No physical-device test, Homebrew Lab retail ELF boot, or HMSTH gameplay is claimed.

## Scope

This release repairs SDK Android project configuration and version metadata. It does not complete PS2 hardware emulation or change HMSTH instruction coverage.
