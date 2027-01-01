#include "ps2sdk/analysis/reachability.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>

using namespace ps2sdk;

TEST(ReachabilityV013Test, TracksIndirectCallsAndMarksDelaySlot) {
    auto bytes = test::BuildValidSyntheticPs2Elf();
    // Replace the first JAL with JALR $ra,$t9. Keep the second instruction
    // as an unsupported SPECIAL encoding to verify the delay slot is reachable.
    test::WriteLe32At(bytes, elf::kElf32EhdrSize + elf::kElf32PhdrSize, 0x0320F809u);
    test::WriteLe32At(bytes, elf::kElf32EhdrSize + elf::kElf32PhdrSize + 4u, 0x000200E9u);

    const auto parsed = elf::ElfAnalyzer::AnalyzeBuffer(bytes, "v013-jalr.elf");
    ASSERT_TRUE(parsed.Ok());
    const auto reach = analysis::ReachabilityAnalyzer::Analyze(bytes, parsed.Value());

    EXPECT_EQ(reach.unresolved_indirect_calls, 1u);
    EXPECT_GE(reach.delay_slots_marked, 1u);
    EXPECT_TRUE(reach.IsReachable(0x00100004u));
    // JALR resumes at PC+8 after the unresolved callee returns.
    EXPECT_TRUE(reach.IsReachable(0x00100008u));
}

TEST(ReachabilityV013Test, KeepsIndirectJumpTargetsExplicitlyUnresolved) {
    auto bytes = test::BuildValidSyntheticPs2Elf();
    // JR $t9; NOP at the entry point.
    test::WriteLe32At(bytes, elf::kElf32EhdrSize + elf::kElf32PhdrSize, 0x03200008u);
    test::WriteLe32At(bytes, elf::kElf32EhdrSize + elf::kElf32PhdrSize + 4u, 0x00000000u);

    const auto parsed = elf::ElfAnalyzer::AnalyzeBuffer(bytes, "v013-jr.elf");
    ASSERT_TRUE(parsed.Ok());
    const auto reach = analysis::ReachabilityAnalyzer::Analyze(bytes, parsed.Value());

    EXPECT_EQ(reach.unresolved_indirect_jumps, 1u);
    EXPECT_TRUE(reach.IsReachable(0x00100004u));
}
