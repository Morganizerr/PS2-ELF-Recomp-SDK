# Vulkan & GS Backend

- **Implemented**:
  - `IVulkanBackend` interface (`graphics/vulkan/include/ps2sdk/vulkan/vk_backend.hpp`).
  - `GsVulkanBackend` staging bridge connecting `gs::GsState` RGBA32 framebuffers to frame submission and verification tests.
  - Android live Vulkan probe (`ProbeVulkanCapabilities()` in `vk_probe.hpp`) querying GPU name, API version, driver version, max 2D texture dimension, and ETC2/BC support.
- **Planned / Not Yet Implemented**: Live `VkDevice` / `VkSwapchainKHR` / `VkPipeline` hardware rasterization, GS VRAM texture atlas/CLUT decoding, alpha/Z-buffer blending, and full PS2 GS compatibility.
