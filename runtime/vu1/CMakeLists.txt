add_library(ps2sdk_vu1 STATIC
    src/vu1_runtime.cpp
)
target_include_directories(ps2sdk_vu1 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ps2sdk_vu1 PUBLIC
    ps2sdk_vu
    ps2sdk_common
    ps2sdk_warnings
)
