#pragma once

#include "ps2sdk/types.hpp"

#include <string>

namespace ps2sdk::vulkan {

struct DeviceCapabilities {
    std::string device_name;
    u32 api_version = 0;
    bool supports_swapchain = false;
    bool supports_bc_textures = false;
    bool supports_etc2_textures = false;
};

struct FramePacingConfig {
    bool vsync_enabled = true;
    u32 target_swapchain_images = 3;
    u32 max_frames_in_flight = 2;
};

// Clean interface for the Android Vulkan GS backend (real VkDevice/VkPipeline
// binding compiles against Vulkan-Headers in Android/desktop Vulkan builds).
class IVulkanBackend {
public:
    virtual ~IVulkanBackend() = default;
    virtual bool Initialize(const FramePacingConfig& config) = 0;
    virtual void Shutdown() = 0;
    [[nodiscard]] virtual DeviceCapabilities QueryCapabilities() const = 0;
    virtual void SubmitFrame() = 0;
};

}  // namespace ps2sdk::vulkan
