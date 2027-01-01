# v0.14.2 Engineering Audit

## User-reported failure

The Android app's `Export Android Native Port (.zip)` action failed with a regex syntax error while extracting generated C++ region functions. The failing pattern attempted to match the final namespace line with an unescaped `}`:

```kotlin
Regex("(?m)^}\\s*//\\s*namespace ps2_game\\s*$")
```

In Java/Kotlin regex syntax, the closing brace is a quantifier metacharacter and must be escaped when used literally. The corrected pattern is:

```kotlin
Regex("(?m)^\\}\\s*//\\s*namespace ps2_game\\s*$")
```

## Changes

- Corrected the namespace terminator pattern in `MainActivity.kt`.
- Added a standalone Kotlin/JVM regression test exercising generated region discovery, final namespace detection, and extraction of the last region body.
- Synchronized the active SDK/app/CLI/JNI/generated metadata version to 0.14.2 and incremented Android `versionCode` to 72.

## Verification

- Kotlin/JVM regression test: PASS (`PASS: region detection, namespace terminator, and body extraction`).
- Host CMake configure/build: NOT VERIFIED; the initial configure attempt exceeded the available execution window and did not leave a usable build cache.
- Android Gradle/NDK APK build: NOT VERIFIED.
- Physical Android Storage Access Framework ZIP export: NOT VERIFIED.
- Retail PS2 game boot/gameplay: NOT VERIFIED.

## Remaining scope

This release fixes the reported export blocker only. It does not claim full R5900/VU instruction coverage, complete runtime compatibility, or a playable retail game port.
