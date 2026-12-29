add_library(ps2sdk_analysis STATIC
    src/cfg.cpp
)
target_include_directories(ps2sdk_analysis PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ps2sdk_analysis PUBLIC
    ps2sdk_mips
    ps2sdk_common
    ps2sdk_warnings
)
