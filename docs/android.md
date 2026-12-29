# Android ARM64 Integration

- **Target**: `arm64-v8a`, `minSdk = 26`, `compileSdk = 34`, NDK `26.3.11579264`, Kotlin + JNI + C++20.
- **Primary Reference Device**: Samsung Galaxy S9+ (`SM-G965F`, Exynos 9810, Android 10, Mali-G72 / Vulkan 1.1).
- **Implemented**: File picker for user-provided ELF32/ISO9660 files, zero-copy `BOOT2` extraction, live R5900 disassembly and C++20 preview, full `.cpp` export, unsupported instruction report with opcode/category, live Vulkan GPU probe (`nativeGetGpuBadge`, `nativeProbeVulkanAndPerf`).
- **Not Included**: No bundled BIOS, ISOs, or copyrighted game assets.
- **Note**: Gradle Wrapper (`gradlew`) is not generated in offline environments without a verified Gradle distribution; CI uses `gradle/actions/setup-gradle@v4` with Gradle `8.7`.
