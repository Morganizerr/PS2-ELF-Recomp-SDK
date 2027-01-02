#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <gtest/gtest.h>

using namespace ps2sdk;

TEST(R5900DecoderV0174, DecodesMovciAndRegisterTrapInstructions) {
    const auto movt = mips::R5900Decoder::Decode(0x1000u,
        (2u << 21) | ((3u << 2 | 1u) << 16) | (4u << 11) | 1u);
    EXPECT_TRUE(movt.is_supported);
    EXPECT_EQ(movt.opcode, mips::Opcode::Movci);

    const auto tge = mips::R5900Decoder::Decode(0x1004u,
        (2u << 21) | (3u << 16) | 0x30u);
    EXPECT_TRUE(tge.is_supported);
    EXPECT_EQ(tge.opcode, mips::Opcode::Tge);
}

TEST(EeRuntimeV0174, MovciUsesSelectedFpuConditionCode) {
    ee::EeRuntime runtime;
    runtime.SetGprU64(2, 0x12345678u);
    runtime.SetGprU64(4, 0u);
    runtime.SetFpuCond(true, 3);
    const u32 movtCc3 = (2u << 21) | ((3u << 2 | 1u) << 16) | (4u << 11) | 1u;
    ASSERT_TRUE(runtime.StepInterpreter(0x1000u, movtCc3));
    EXPECT_EQ(runtime.GetGprU64(4), 0x12345678u);

    runtime.SetGprU64(4, 0u);
    runtime.SetFpuCond(false, 3);
    const u32 movfCc3 = (2u << 21) | ((3u << 2) << 16) | (4u << 11) | 1u;
    ASSERT_TRUE(runtime.StepInterpreter(0x1004u, movfCc3));
    EXPECT_EQ(runtime.GetGprU64(4), 0x12345678u);
}

TEST(EeRuntimeV0174, TrapInstructionRaisesTrapExceptionOnlyWhenConditionMatches) {
    ee::EeRuntime runtime;
    runtime.SetGprU64(2, 9);
    runtime.SetGprU64(3, 4);
    bool trapped = false;
    runtime.SetExceptionHandler([&](ee::EeRuntime&, ee::ExceptionCode code, GuestAddress) {
        trapped = code == ee::ExceptionCode::Trap;
    });

    const u32 tge = (2u << 21) | (3u << 16) | 0x30u;
    ASSERT_TRUE(runtime.StepInterpreter(0x2000u, tge));
    EXPECT_TRUE(trapped);
}

