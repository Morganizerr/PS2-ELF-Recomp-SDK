#pragma once

#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/types.hpp"

#include <string>
#include <vector>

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

// Concrete GS-connected presentation backend that stages GS RGBA32 framebuffers
// for Vulkan upload (used directly on headless Linux tests and as staging layer on Android).
class GsVulkanBackend final : public IVulkanBackend {
public:
    explicit GsVulkanBackend(gs::GsState& gs) : gs_(gs) {}

    bool Initialize(const FramePacingConfig& config) override {
        config_ = config;
        initialized_ = true;
        frames_submitted_ = 0;
        if (gs_.fb_width == 0 || gs_.fb_height == 0) {
            gs_.ConfigureFramebuffer(640, 448);
        }
        staging_buffer_.resize(gs_.framebuffer.size(), 0);
        return true;
    }

    void Shutdown() override {
        initialized_ = false;
        staging_buffer_.clear();
    }

    [[nodiscard]] DeviceCapabilities QueryCapabilities() const override {
        DeviceCapabilities caps;
        caps.device_name = "GsVulkanStagingBackend";
        caps.api_version = (1u << 22) | (1u << 12);  // Vulkan 1.1 target
        caps.supports_swapchain = true;
        caps.supports_bc_textures = false;
        caps.supports_etc2_textures = true;
        return caps;
    }

    void SubmitFrame() override {
        if (!initialized_) return;
        staging_buffer_ = gs_.framebuffer;
        ++frames_submitted_;
    }

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }
    [[nodiscard]] u64 FramesSubmitted() const noexcept { return frames_submitted_; }
    [[nodiscard]] const std::vector<u32>& StagingBuffer() const noexcept { return staging_buffer_; }
    [[nodiscard]] const FramePacingConfig& Config() const noexcept { return config_; }

private:
    gs::GsState& gs_;
    FramePacingConfig config_{};
    bool initialized_ = false;
    u64 frames_submitted_ = 0;
    std::vector<u32> staging_buffer_;
};

}  // namespace ps2sdk::vulkan
