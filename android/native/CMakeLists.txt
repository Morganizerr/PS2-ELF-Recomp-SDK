cmake_minimum_required(VERSION 3.20)
project(ps2sdk_android_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build the exact same SDK libraries used by host tools/tests. This prevents
# Android from silently compiling a stale, partial copy of the core sources.
set(PS2SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(PS2SDK_BUILD_CLI OFF CACHE BOOL "Disable host CLI in Android build" FORCE)
set(PS2SDK_BUILD_TESTS OFF CACHE BOOL "Disable host tests in Android build" FORCE)
add_subdirectory("${PS2SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/ps2sdk-core")

add_library(ps2sdk_native SHARED native_bridge.cpp)
target_compile_definitions(ps2sdk_native PRIVATE PS2SDK_ENABLE_VULKAN=1)
target_compile_options(ps2sdk_native PRIVATE -Wall -Wextra)
target_include_directories(ps2sdk_native PRIVATE
    ${PS2SDK_ROOT}/runtime/dma/include
    ${PS2SDK_ROOT}/runtime/sif/include
    ${PS2SDK_ROOT}/runtime/iop/include
    ${PS2SDK_ROOT}/runtime/vif/include
    ${PS2SDK_ROOT}/runtime/gif/include
    ${PS2SDK_ROOT}/runtime/gs/include
    ${PS2SDK_ROOT}/runtime/spu2/include
    ${PS2SDK_ROOT}/runtime/homelab/include
    ${PS2SDK_ROOT}/graphics/vulkan/include
    ${PS2SDK_ROOT}/compiler/project/include
    ${PS2SDK_ROOT}/tools/profiler/include
)

find_library(log-lib log REQUIRED)
# Android's NDK Vulkan loader stub is available from API 24. Keep this in
# sync with android/app/build.gradle.kts minSdk to avoid CXX1429 at configure.
if(ANDROID AND CMAKE_SYSTEM_VERSION VERSION_LESS 24)
    message(FATAL_ERROR "Vulkan native linking requires Android API 24+; raise minSdk to 24 or disable Vulkan")
endif()
find_library(vulkan-lib vulkan REQUIRED)
find_library(android-lib android REQUIRED)
target_link_libraries(ps2sdk_native PRIVATE
    ps2sdk_recompiler
    ps2sdk_ee
    ps2sdk_vu
    ps2sdk_vu1
    ps2sdk_cdvd
    ps2sdk_hw_headers
    ${log-lib}
    ${vulkan-lib}
    ${android-lib}
)
