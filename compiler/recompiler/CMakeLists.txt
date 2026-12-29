add_library(ps2sdk_recompiler STATIC
    src/recompiler.cpp
)
target_include_directories(ps2sdk_recompiler PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ps2sdk_recompiler PUBLIC
    ps2sdk_elf
    ps2sdk_mips
    ps2sdk_analysis
    ps2sdk_ir
    ps2sdk_common
    ps2sdk_warnings
)
