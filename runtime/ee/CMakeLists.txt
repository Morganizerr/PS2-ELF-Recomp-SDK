add_library(ps2sdk_ee STATIC
    src/ee_runtime.cpp
    src/ee_scheduler.cpp
    include/ps2sdk/ee/ee_execution_session.hpp
)
target_include_directories(ps2sdk_ee PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ps2sdk_ee PUBLIC
    ps2sdk_mips
    ps2sdk_common
    ps2sdk_warnings
)
