add_executable(ps2sdk
    src/main.cpp
)

target_link_libraries(ps2sdk PRIVATE
    ps2sdk_recompiler
    ps2sdk_analysis
    ps2sdk_mips
    ps2sdk_elf
    ps2sdk_cdvd
    ps2sdk_ee
    ps2sdk_vu
    ps2sdk_hw_headers
    ps2sdk_common
    ps2sdk_warnings
)
