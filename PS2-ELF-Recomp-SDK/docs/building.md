# Building PS2-ELF-Recomp-SDK v0.5.1

## Host (Linux, C++20)
Requirements: CMake 3.20+, Ninja, GCC 11+ or Clang 14+, GoogleTest (`libgtest-dev`, or fetched via CMake `FetchContent`).
```bash
cmake --preset linux-release
cmake --build --preset linux-release --parallel
ctest --preset linux-release --output-on-failure
```

## Android ARM64 (`arm64-v8a`)
Requirements: JDK 17, Android SDK (API 34), Android NDK `26.3.11579264`, Gradle 8.7.
```bash
cd android
gradle :app:assembleDebug
```
