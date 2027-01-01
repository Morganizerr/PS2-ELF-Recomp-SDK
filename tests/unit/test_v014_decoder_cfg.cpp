#include "ps2sdk/analysis/reachability.hpp"
#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <vector>

using namespace ps2sdk;

TEST(R5900DecoderV014Test, NegativeBranchDisplacementUsesDefinedArithmetic) {
    // BEQ $zero,$zero,-1 at 0x00100010 branches to PC+4-4 = PC.
    const auto insn = mips::R5900Decoder::Decode(0x00100010u, 0x1000FFFFu);
    EXPECT_TRUE(insn.is_supported);
    EXPECT_TRUE(insn.is_branch);
    EXPECT_EQ(insn.target, 0x00100010u);
}

TEST(R5900DecoderV014Test, DirectJumpUsesPcPlusFourRegionAtBoundary) {
    const auto insn = mips::R5900Decoder::Decode(0x0FFFFFFCu, 0x08000000u);
    EXPECT_TRUE(insn.is_supported);
    EXPECT_EQ(insn.target, 0x10000000u);
}

TEST(ReachabilityV014Test, EretRecognitionRequiresExactEncoding) {
    auto bytes = test::BuildValidSyntheticPs2Elf();
    // A COP0 CO encoding sharing funct=0x18 is not ERET unless the complete
    // instruction word matches the architectural ERET encoding.
    test::WriteLe32At(bytes, elf::kElf32EhdrSize + elf::kElf32PhdrSize,
                      0x42000058u);
    const auto parsed = elf::ElfAnalyzer::AnalyzeBuffer(bytes, "v014-not-eret.elf");
    ASSERT_TRUE(parsed.Ok());
    const auto reach = analysis::ReachabilityAnalyzer::Analyze(bytes, parsed.Value());
    EXPECT_EQ(reach.unresolved_indirect_jumps, 0u);
}


TEST(CfgV014Test, DirectCallKeepsReturnContinuationAfterDelaySlot) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x0C040100u)); // JAL 0x00100400
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100008u, 0x03E00008u)); // JR $ra
    code.push_back(mips::R5900Decoder::Decode(0x0010000Cu, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100400u, 0x03E00008u)); // callee JR $ra
    code.push_back(mips::R5900Decoder::Decode(0x00100404u, 0x00000000u)); // delay slot

    const auto cfg = analysis::CfgBuilder::Build(0x00100000u, code);
    const auto caller = std::find_if(cfg.blocks.begin(), cfg.blocks.end(), [](const auto& bb) {
        return bb.start_pc == 0x00100000u;
    });
    ASSERT_NE(caller, cfg.blocks.end());
    EXPECT_NE(std::find(caller->successors.begin(), caller->successors.end(), 0x00100400u),
              caller->successors.end());
    EXPECT_NE(std::find(caller->successors.begin(), caller->successors.end(), 0x00100008u),
              caller->successors.end());
}
