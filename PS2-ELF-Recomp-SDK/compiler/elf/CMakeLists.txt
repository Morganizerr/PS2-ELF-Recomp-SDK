add_library(ps2sdk_elf STATIC
    src/elf_analyzer.cpp
)

target_include_directories(ps2sdk_elf PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(ps2sdk_elf PUBLIC
    ps2sdk_common
    ps2sdk_warnings
)
