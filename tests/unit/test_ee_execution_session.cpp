#include "ps2sdk/ee/ee_execution_session.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>

namespace {

TEST(EeExecutionSession, LoadsElfAndExecutesEntryAcrossFrameSlice) {
    using namespace ps2sdk;
    auto bytes = test::BuildValidSyntheticPs2Elf();
    // Entry: addiu t0,zero,42; jr ra; nop.
    test::WriteLe32At(bytes, 84, 0x2408002Au);
    test::WriteLe32At(bytes, 88, 0x03E00008u);
    test::WriteLe32At(bytes, 92, 0x00000000u);

    auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(bytes, "ee-execution-session-test.elf");
    ASSERT_TRUE(analysis.Ok()) << analysis.GetError().message;

    ee::EeExecutionSession session(2u * 1024u * 1024u);
    auto boot = session.BootElf(bytes, analysis.Value());
    ASSERT_TRUE(boot.Ok()) << boot.GetError().message;
    EXPECT_EQ(boot.Value(), 0x00100000u);
    ASSERT_TRUE(session.IsRunning());

    const auto frame = session.RunFrame(3u);
    EXPECT_EQ(frame.instructions_executed, 3u);
    EXPECT_EQ(session.Runtime().GetGprU32(8u), 42u);
    EXPECT_EQ(frame.reason, ee::EeSliceStopReason::BudgetExhausted);
}

}  // namespace
