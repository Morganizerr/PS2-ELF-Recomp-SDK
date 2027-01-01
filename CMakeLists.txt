cmake_minimum_required(VERSION 3.20)

project(PS2ELFRecompSDK
    VERSION 0.9.23
    DESCRIPTION "Open-source PlayStation 2 static recompilation SDK targeting Android ARM64"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PS2SDK_BUILD_CLI "Build the ps2sdk / ps2recomp developer CLI" ON)
option(PS2SDK_BUILD_TESTS "Build GoogleTest unit and differential tests" ON)
option(PS2SDK_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

add_library(ps2sdk_warnings INTERFACE)
if(MSVC)
    target_compile_options(ps2sdk_warnings INTERFACE /W4)
    if(PS2SDK_WARNINGS_AS_ERRORS)
        target_compile_options(ps2sdk_warnings INTERFACE /WX)
    endif()
else()
    target_compile_options(ps2sdk_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(PS2SDK_WARNINGS_AS_ERRORS)
        target_compile_options(ps2sdk_warnings INTERFACE -Werror)
    endif()
endif()

# Core shared runtime utilities
add_library(ps2sdk_common STATIC
    runtime/common/src/logger.cpp
)
target_include_directories(ps2sdk_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/common/include
)
target_link_libraries(ps2sdk_common PUBLIC ps2sdk_warnings)

# Compiler modules
add_subdirectory(compiler/elf)
add_subdirectory(compiler/mips)
add_subdirectory(compiler/analysis)
add_subdirectory(compiler/ir)
add_subdirectory(compiler/recompiler)

# Runtime modules
add_subdirectory(runtime/ee)

add_library(ps2sdk_vu STATIC
    runtime/vu0/src/vector_unit.cpp
)
target_include_directories(ps2sdk_vu PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/vu0/include
)
target_link_libraries(ps2sdk_vu PUBLIC ps2sdk_common ps2sdk_warnings)

add_library(ps2sdk_vu1 STATIC
    runtime/vu1/src/vu1_runtime.cpp
)
target_include_directories(ps2sdk_vu1 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/vu1/include
)
target_link_libraries(ps2sdk_vu1 PUBLIC ps2sdk_vu ps2sdk_common ps2sdk_warnings)

add_library(ps2sdk_cdvd STATIC
    runtime/cdvd/src/iso9660_extractor.cpp
)
target_include_directories(ps2sdk_cdvd PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/cdvd/include
)
target_link_libraries(ps2sdk_cdvd PUBLIC ps2sdk_elf ps2sdk_common ps2sdk_warnings)

# Header-only hardware & graphics interfaces
add_library(ps2sdk_hw_headers INTERFACE)
target_include_directories(ps2sdk_hw_headers INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/dma/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/sif/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/iop/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/vif/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/gif/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/gs/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/spu2/include
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/homelab/include
    ${CMAKE_CURRENT_SOURCE_DIR}/graphics/vulkan/include
    ${CMAKE_CURRENT_SOURCE_DIR}/compiler/project/include
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/profiler/include
)

# Developer CLI (host builds only unless explicitly enabled)
if(PS2SDK_BUILD_CLI AND NOT ANDROID)
    add_subdirectory(compiler/cli)
endif()

# Testing (GoogleTest)
if(PS2SDK_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_subdirectory(tests)
endif()
