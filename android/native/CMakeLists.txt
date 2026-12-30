cmake_minimum_required(VERSION 3.20)
project(ps2sdk_android_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PS2SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_library(ps2sdk_native SHARED
    native_bridge.cpp
    ${PS2SDK_ROOT}/runtime/common/src/logger.cpp
    ${PS2SDK_ROOT}/compiler/elf/src/elf_analyzer.cpp
    ${PS2SDK_ROOT}/compiler/mips/src/r5900_decoder.cpp
    ${PS2SDK_ROOT}/compiler/analysis/src/cfg.cpp
    ${PS2SDK_ROOT}/compiler/ir/src/ir.cpp
    ${PS2SDK_ROOT}/compiler/recompiler/src/recompiler.cpp
    ${PS2SDK_ROOT}/runtime/ee/src/ee_runtime.cpp
    ${PS2SDK_ROOT}/runtime/vu0/src/vector_unit.cpp
    ${PS2SDK_ROOT}/runtime/vu1/src/vu1_runtime.cpp
    ${PS2SDK_ROOT}/runtime/cdvd/src/iso9660_extractor.cpp
)

target_compile_definitions(ps2sdk_native PRIVATE
    PS2SDK_ENABLE_VULKAN=1
)

target_include_directories(ps2sdk_native PRIVATE
    ${PS2SDK_ROOT}/runtime/common/include
    ${PS2SDK_ROOT}/compiler/elf/include
    ${PS2SDK_ROOT}/compiler/mips/include
    ${PS2SDK_ROOT}/compiler/analysis/include
    ${PS2SDK_ROOT}/compiler/ir/include
    ${PS2SDK_ROOT}/compiler/recompiler/include
    ${PS2SDK_ROOT}/compiler/project/include
    ${PS2SDK_ROOT}/runtime/ee/include
    ${PS2SDK_ROOT}/runtime/vu0/include
    ${PS2SDK_ROOT}/runtime/vu1/include
    ${PS2SDK_ROOT}/runtime/dma/include
    ${PS2SDK_ROOT}/runtime/sif/include
    ${PS2SDK_ROOT}/runtime/iop/include
    ${PS2SDK_ROOT}/runtime/cdvd/include
    ${PS2SDK_ROOT}/runtime/vif/include
    ${PS2SDK_ROOT}/runtime/gif/include
    ${PS2SDK_ROOT}/runtime/gs/include
    ${PS2SDK_ROOT}/runtime/spu2/include
    ${PS2SDK_ROOT}/runtime/homelab/include
    ${PS2SDK_ROOT}/graphics/vulkan/include
    ${PS2SDK_ROOT}/tools/profiler/include
)

find_library(log-lib log)
find_library(vulkan-lib vulkan)
find_library(android-lib android)

target_link_libraries(ps2sdk_native PRIVATE
    ${log-lib}
    ${vulkan-lib}
    ${android-lib}
)
