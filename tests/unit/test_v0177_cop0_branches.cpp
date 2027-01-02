#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <gtest/gtest.h>

using namespace ps2sdk;

TEST(R5900DecoderV0177, DecodesAllCop0BranchConditionVariants) {
    constexpr u32 kPc = 0x1000u;
    for (u32 variant = 0; variant < 4; ++variant) {
        const u32 raw = (0x10u << 26) | (0x08u << 21) | (variant << 16) | 4u;
        const auto decoded = mips::R5900Decoder::Decode(kPc, raw);
        ASSERT_TRUE(decoded.is_supported) << "variant=" << variant;
        EXPECT_TRUE(decoded.is_branch);
        EXPECT_TRUE(decoded.has_delay_slot);
        EXPECT_EQ(decoded.is_branch_likely, variant >= 2);
        const auto expected = static_cast<mips::Opcode>(
            static_cast<u32>(mips::Opcode::Bc0f) + variant);
        EXPECT_EQ(decoded.opcode, expected);
        EXPECT_EQ(decoded.target, 0x1014u);
    }
}

TEST(EeRuntimeV0177, Cop0BranchesUseConditionSignalAndPreserveDelaySlotRules) {
    constexpr GuestAddress kPc = 0x2000u;
    constexpr GuestAddress kTarget = 0x2014u;
    auto encode_bc0 = [](u32 variant, u32 imm = 4u) {
        return (0x10u << 26) | (0x08u << 21) | (variant << 16) | (imm & 0xFFFFu);
    };

    ee::EeRuntime runtime;
    runtime.SetCop0BranchCondition(true);
    ASSERT_TRUE(runtime.StepInterpreter(kPc, encode_bc0(1))); // BC0T
    EXPECT_TRUE(runtime.IsBranchPending());
    EXPECT_TRUE(runtime.IsInDelaySlot());
    EXPECT_EQ(runtime.GetBranchTarget(), kTarget);

    runtime.ClearBranchState();
    runtime.SetCop0BranchCondition(false);
    ASSERT_TRUE(runtime.StepInterpreter(kPc, encode_bc0(0))); // BC0F
    EXPECT_TRUE(runtime.IsBranchPending());
    EXPECT_EQ(runtime.GetBranchTarget(), kTarget);

    runtime.ClearBranchState();
    runtime.SetCop0BranchCondition(true);
    ASSERT_TRUE(runtime.StepInterpreter(kPc, encode_bc0(2))); // BC0FL not taken
    EXPECT_FALSE(runtime.IsBranchPending());
    EXPECT_FALSE(runtime.IsInDelaySlot());
    EXPECT_TRUE(runtime.SaveState(false).nullify_delay_slot);

    runtime.ClearBranchState();
    runtime.SetCop0BranchCondition(false);
    ASSERT_TRUE(runtime.StepInterpreter(kPc, encode_bc0(3))); // BC0TL not taken
    EXPECT_FALSE(runtime.IsBranchPending());
    EXPECT_TRUE(runtime.SaveState(false).nullify_delay_slot);
}

TEST(EeRuntimeV0177, Cop0BranchConditionSurvivesSnapshotRoundTrip) {
    ee::EeRuntime source;
    source.SetCop0BranchCondition(true);
    const auto snapshot = source.SaveState(false);

    ee::EeRuntime restored;
    ASSERT_TRUE(restored.LoadState(snapshot));
    EXPECT_TRUE(restored.GetCop0BranchCondition());
}

