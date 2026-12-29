# Known Limitations (v0.5.1)

1. **No Commercial Game Support**: v0.5.1 targets clean-room homebrew testing and SDK architecture verification.
2. **COP2 / VU0 Macro**: Decoded with explicit category/opcode diagnostics; execution bridge to `VectorUnit` is not yet implemented.
3. **VU1 & IOP**: Memory/register interfaces and vector math helpers exist, but full microprogram and R3000A execution loops are not yet implemented.
4. **Vulkan Hardware Rendering**: `GsVulkanBackend` stages `GsState` RGBA32 framebuffers for headless testing, and `vk_probe.hpp` queries live Android Vulkan GPUs; full `VkPipeline` swapchain rendering of GS primitives is planned for a future release.
5. **SPU2 Audio**: Voice state, 2 MB RAM, and silence mixing are implemented; ADPCM decoding and Android AAudio/Oboe output are not yet implemented.
6. **Offline Verification Scope**: In the sandbox environment without `cmake`, `ninja`, `clang++`, `libgtest-dev`, or the Android NDK, C++20 sources and tests were verified directly via `g++ 12.2.0` and a local GTest-compatible test runner. Android APK builds and Clang CI jobs must be verified on GitHub Actions.
