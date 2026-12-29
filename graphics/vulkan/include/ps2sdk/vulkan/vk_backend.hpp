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

struct TestSceneResult {
    bool passed = false;
    u32 fb_width = 0;
    u32 fb_height = 0;
    u64 pixels_drawn = 0;
    u32 center_pixel_rgba = 0;
    u32 corner_pixel_rgba = 0;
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

    // Renders a deterministic known test scene through GS and stages it for Vulkan upload.
    TestSceneResult RenderTestScene(u32 width = 160, u32 height = 120) {
        TestSceneResult res;
        if (!initialized_) return res;
        gs_.ConfigureFramebuffer(width, height);
        gs_.ClearFramebuffer(0xFF141211u, 0u);  // obsidian charcoal clear

        auto pack_xyz = [](u32 x, u32 y, u32 z) -> u64 {
            return (static_cast<u64>(x << 4)) |
                   (static_cast<u64>(y << 4) << 16) |
                   (static_cast<u64>(z) << 32);
        };

        // Background amber sprite
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Prim), static_cast<u64>(gs::GsPrimType::Sprite));
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Rgbaq), 0x800B9EF5u);
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), pack_xyz(20, 20, 10));
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), pack_xyz(140, 100, 10));

        // Center bright triangle with depth test
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Test_1), (1u << 16) | (2u << 17));  // ZTE=1, ZTST=GEQUAL
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Prim), static_cast<u64>(gs::GsPrimType::Triangle));
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Rgbaq), 0x804DD3FCu);
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), pack_xyz(width / 2, 30, 50));
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), pack_xyz(50, 90, 50));
        gs_.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), pack_xyz(110, 90, 50));

        SubmitFrame();

        res.fb_width = width;
        res.fb_height = height;
        res.pixels_drawn = gs_.pixels_written;
        res.center_pixel_rgba = staging_buffer_[(height / 2) * width + (width / 2)];
        res.corner_pixel_rgba = staging_buffer_[0];
        res.passed = (res.pixels_drawn > 0) &&
                     (res.center_pixel_rgba == 0x804DD3FCu) &&
                     (res.corner_pixel_rgba == 0xFF141211u);
        return res;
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
