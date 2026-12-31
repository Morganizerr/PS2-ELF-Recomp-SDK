add_library(ps2sdk_mips STATIC
    src/r5900_decoder.cpp
)

target_include_directories(ps2sdk_mips PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(ps2sdk_mips PUBLIC
    ps2sdk_common
    ps2sdk_warnings
)
