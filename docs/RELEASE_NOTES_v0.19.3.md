# PS2-ELF-Recomp-SDK v0.19.3

## Focus

Repair the SDK Android application's project configuration and synchronize release metadata before continuing game-specific HMSTH work.

## Changes

- Added `android/build.gradle.kts` with Android Gradle Plugin 8.6.1 and Kotlin Android plugin 2.0.21.
- Added `android/app/build.gradle.kts` with AppCompat, compile SDK 35, Java/Kotlin 17, CMake 3.22.1, NDK-compatible native build and `arm64-v8a` ABI filter.
- Added the AppCompat theme resource referenced by `AndroidManifest.xml`.
- Updated Android CI to install SDK 35 and run the release metadata validator before APK build.
- Synchronized version reporting in CMake, CLI, JNI, Kotlin UI, project generator, Homebrew Lab headers and regression tests.
- Added `tools/validate_sdk_release.py`.
- Corrected archive root folder identity.

## Validation boundaries

The metadata validator and source regression script are expected to pass locally. The host CMake build is being resumed from the compiler stage. Android Gradle/NDK build requires GitHub Actions or an environment with Android SDK/NDK installed. APK installation and device runtime remain separate verification gates.

No claim of complete PS2 emulation or playable HMSTH is made by this release.
