add_library(ps2sdk_ir STATIC
    src/ir.cpp
)
target_include_directories(ps2sdk_ir PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ps2sdk_ir PUBLIC
    ps2sdk_analysis
    ps2sdk_mips
    ps2sdk_common
    ps2sdk_warnings
)
