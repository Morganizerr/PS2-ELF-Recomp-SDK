include(FetchContent)
find_package(Threads REQUIRED)

find_package(GTest QUIET)
if(NOT GTest_FOUND)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    # Some upstream emulator trees vendor a compact GoogleTest build that
    # exposes only `gtest` (with its own main) rather than the canonical
    # GTest::gtest_main imported target. Normalize that target for this suite.
    if(TARGET gtest AND NOT TARGET GTest::gtest_main)
        add_library(GTest::gtest_main ALIAS gtest)
    endif()
endif()

add_executable(ps2sdk_unit_tests
    unit/test_elf_parser.cpp
    unit/test_recomp_pipeline.cpp
    unit/test_differential.cpp
    unit/test_v060_subsystems.cpp
    unit/test_v061_fixes.cpp
    unit/test_disc_bin.cpp
    unit/test_homebrew_disc_boot.cpp
    unit/test_v065_accuracy.cpp
    unit/test_v066_mmi_fpu.cpp
    unit/test_v067_mmi1_usat.cpp
    unit/test_v068_vnop.cpp
    unit/test_iop_elf_loader.cpp
    unit/test_v013_reachability.cpp
    unit/test_v014_decoder_cfg.cpp
    unit/test_v0152_mmi_semantics.cpp
    unit/test_v0161_mmi_static_lowering.cpp
    unit/test_v0163_vu1_path1.cpp
    unit/test_v0174_movci_traps.cpp
    unit/test_v0177_cop0_branches.cpp
    unit/test_v0180_dmac_mmio.cpp
    unit/test_v0181_dmac_intc.cpp
    unit/test_v0182_interrupt_acceptance.cpp
    unit/test_v0183_interrupt_entry.cpp
    unit/test_v0184_scheduler_interrupt.cpp
    unit/test_v0186_coverage.cpp
    unit/test_v0187_cop0_tlb.cpp
    unit/test_v0192_disc_boot_loader.cpp
    unit/test_ee_scheduler.cpp
    unit/test_ee_execution_session.cpp
)

target_link_libraries(ps2sdk_unit_tests PRIVATE
    ps2sdk_recompiler
    ps2sdk_analysis
    ps2sdk_mips
    ps2sdk_elf
    ps2sdk_cdvd
    ps2sdk_ee
    ps2sdk_vu
    ps2sdk_vu1
    ps2sdk_hw_headers
    ps2sdk_common
    ps2sdk_warnings
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(ps2sdk_unit_tests)
