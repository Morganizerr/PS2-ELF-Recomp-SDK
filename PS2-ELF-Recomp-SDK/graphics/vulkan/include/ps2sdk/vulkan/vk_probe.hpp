#pragma once

#include <sstream>
#include <string>

#if defined(__ANDROID__) && defined(PS2SDK_ENABLE_VULKAN)
#include <vulkan/vulkan.h>
#endif

namespace ps2sdk::vulkan {

inline std::string ProbeVulkanCapabilities() {
#if defined(__ANDROID__) && defined(PS2SDK_ENABLE_VULKAN)
    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "PS2 ELF Recomp SDK";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 5, 1);
    app_info.pEngineName = "PS2Recomp";
    app_info.engineVersion = VK_MAKE_VERSION(0, 5, 1);
    app_info.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create_info.pApplicationInfo = &app_info;

    VkInstance instance = VK_NULL_HANDLE;
    const VkResult res = vkCreateInstance(&create_info, nullptr, &instance);
    if (res != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        return "Vulkan: vkCreateInstance failed (VkResult=" + std::to_string(static_cast<int>(res)) + ")";
    }

    uint32_t gpu_count = 0;
    vkEnumeratePhysicalDevices(instance, &gpu_count, nullptr);
    std::ostringstream oss;
    oss << "=== Live Android Vulkan Device Probe ===\n"
        << "Vulkan GPUs Found: " << gpu_count << "\n";

    if (gpu_count > 0) {
        VkPhysicalDevice gpu = VK_NULL_HANDLE;
        uint32_t fetch = 1;
        vkEnumeratePhysicalDevices(instance, &fetch, &gpu);
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu, &props);
        VkPhysicalDeviceFeatures feats{};
        vkGetPhysicalDeviceFeatures(gpu, &feats);
        const uint32_t maj = VK_VERSION_MAJOR(props.apiVersion);
        const uint32_t min = VK_VERSION_MINOR(props.apiVersion);
        const uint32_t pat = VK_VERSION_PATCH(props.apiVersion);
        oss << "GPU Name:       " << props.deviceName << "\n"
            << "Vulkan API:     " << maj << "." << min << "." << pat << "\n"
            << "Driver Version: " << props.driverVersion << "\n"
            << "Vendor ID:      0x" << std::hex << props.vendorID << std::dec << "\n"
            << "Device Type:    " << (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "INTEGRATED_GPU" : "OTHER") << "\n"
            << "Max Tex 2D:     " << props.limits.maxImageDimension2D << " px\n"
            << "ETC2 Support:   " << (feats.textureCompressionETC2 ? "YES" : "NO") << "\n"
            << "BC Support:     " << (feats.textureCompressionBC ? "YES" : "NO") << "\n";
    }

    vkDestroyInstance(instance, nullptr);
    return oss.str();
#else
    return "=== Vulkan Device Probe ===\nVulkan probe not enabled in this host build.\n";
#endif
}

}  // namespace ps2sdk::vulkan
