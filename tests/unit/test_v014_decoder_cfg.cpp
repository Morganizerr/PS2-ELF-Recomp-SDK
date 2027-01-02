#include "ps2sdk/ee/ee_runtime.hpp"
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

TEST(CfgV014Test, OrdinaryLeaderSplitPreservesFallthroughAndPredecessor) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x24080001u));
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x10000001u)); // BEQ -> 0x0010000c
    code.push_back(mips::R5900Decoder::Decode(0x00100008u, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x0010000Cu, 0x25080001u)); // target/fallthrough
    code.push_back(mips::R5900Decoder::Decode(0x00100010u, 0x03E00008u));
    code.push_back(mips::R5900Decoder::Decode(0x00100014u, 0x00000000u));

    const auto cfg = analysis::CfgBuilder::Build(0x00100000u, code);
    const auto first = std::find_if(cfg.blocks.begin(), cfg.blocks.end(), [](const auto& bb) {
        return bb.start_pc == 0x00100000u;
    });
    const auto target = std::find_if(cfg.blocks.begin(), cfg.blocks.end(), [](const auto& bb) {
        return bb.start_pc == 0x0010000Cu;
    });
    ASSERT_NE(first, cfg.blocks.end());
    ASSERT_NE(target, cfg.blocks.end());
    EXPECT_NE(std::find(first->successors.begin(), first->successors.end(), 0x0010000Cu),
              first->successors.end());
    EXPECT_NE(std::find(target->predecessors.begin(), target->predecessors.end(), 0x00100000u),
              target->predecessors.end());
}

TEST(CfgV014Test, AddressDiscontinuityStartsNewBlockWithoutInventingEdge) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x24080001u));
    code.push_back(mips::R5900Decoder::Decode(0x00100020u, 0x24090002u));
    const auto cfg = analysis::CfgBuilder::Build(0x00100000u, code);
    ASSERT_EQ(cfg.blocks.size(), 2u);
    EXPECT_TRUE(cfg.blocks[0].successors.empty());
}

TEST(CfgV014Test, EntryPointInsideRegionBecomesBlockLeader) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x24080001u));
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x24090002u));
    const auto cfg = analysis::CfgBuilder::Build(0x00100004u, code);
    ASSERT_EQ(cfg.blocks.size(), 2u);
    EXPECT_EQ(cfg.blocks[1].start_pc, 0x00100004u);
}


TEST(R5900DecoderV016Test, DecodesR5900MfsaAndMtsaTransfers) {
    // SPECIAL funct 0x28 = MFSA rd; funct 0x29 = MTSA rs.
    const auto mfsa = mips::R5900Decoder::Decode(0x00100000u, 0x00001828u);
    const auto mtsa = mips::R5900Decoder::Decode(0x00100004u, 0x00200029u);
    ASSERT_TRUE(mfsa.is_supported);
    ASSERT_TRUE(mtsa.is_supported);
    EXPECT_EQ(mfsa.opcode, mips::Opcode::Mfsa);
    EXPECT_EQ(mtsa.opcode, mips::Opcode::Mtsa);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(mfsa), "mfsa $v1");
    EXPECT_EQ(mips::R5900Decoder::Disassemble(mtsa), "mtsa $at");
}


TEST(EeRuntimeV016Test, MtsaMasksToSevenBitShiftAmountRegister) {
    ee::EeRuntime runtime;
    runtime.SetGprU32(1, 0xFFFFFFFFu);
    const auto mtsa = mips::R5900Decoder::Decode(0x00100000u, 0x00200029u);
    ASSERT_TRUE(runtime.StepInterpreter(mtsa.pc, mtsa.raw));
    EXPECT_EQ(runtime.GetSa(), 0x7Fu);
}


TEST(FunctionAnalyzerV019Test, PreservesMultipleCandidateStartProvenanceSources) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x0C040100u)); // JAL 0x00100400
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100008u, 0x03E00008u)); // JR $ra
    code.push_back(mips::R5900Decoder::Decode(0x0010000Cu, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100010u, 0x27BDFFF0u)); // stack frame
    code.push_back(mips::R5900Decoder::Decode(0x00100014u, 0xAFBF0000u)); // save ra
    code.push_back(mips::R5900Decoder::Decode(0x00100018u, 0x24080001u)); // body
    code.push_back(mips::R5900Decoder::Decode(0x0010001Cu, 0x25080001u)); // body
    code.push_back(mips::R5900Decoder::Decode(0x00100400u, 0x03E00008u)); // callee entry
    code.push_back(mips::R5900Decoder::Decode(0x00100404u, 0x00000000u)); // delay slot

    const auto db = analysis::FunctionAnalyzer::Analyze(0x00100000u, code);
    const auto find = [&](GuestAddress pc) -> const analysis::FunctionInfo* {
        const auto it = std::find_if(db.functions.begin(), db.functions.end(),
            [&](const auto& fn) { return fn.start_pc == pc; });
        return it == db.functions.end() ? nullptr : &*it;
    };
    const auto* entry = find(0x00100000u);
    const auto* post_return = find(0x00100010u);
    const auto* callee = find(0x00100400u);
    ASSERT_NE(entry, nullptr);
    ASSERT_NE(post_return, nullptr);
    ASSERT_NE(callee, nullptr);
    EXPECT_TRUE(entry->from_entry_point);
    EXPECT_TRUE(entry->from_region_start);
    EXPECT_TRUE(post_return->from_post_return_heuristic);
    EXPECT_TRUE(callee->from_direct_call);
}

TEST(FunctionAnalyzerV0199Test, DoesNotExcludeTinyPostReturnLeafFunction) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x03E00008u)); // JR $ra
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100008u, 0x24080001u)); // candidate body
    code.push_back(mips::R5900Decoder::Decode(0x0010000Cu, 0x24090002u)); // candidate body
    code.push_back(mips::R5900Decoder::Decode(0x00100010u, 0x240A0003u)); // candidate body
    code.push_back(mips::R5900Decoder::Decode(0x00100014u, 0x01EED0BEu)); // data-like word
    code.push_back(mips::R5900Decoder::Decode(0x00100018u, 0x01EEDC8Bu)); // data-like word
    for (GuestAddress pc = 0x0010001Cu; pc < 0x00100080u; pc += 4u) {
        code.push_back(mips::R5900Decoder::Decode(pc, 0x00000000u));
    }
    code.push_back(mips::R5900Decoder::Decode(0x00100080u, 0x03E00008u));
    const auto db = analysis::FunctionAnalyzer::Analyze(
        0x00100000u, code, {{0x00100080u, "next_symbol"}});
    const auto candidate = std::find_if(db.functions.begin(), db.functions.end(),
        [](const auto& fn) { return fn.start_pc == 0x00100008u; });
    ASSERT_NE(candidate, db.functions.end());
    EXPECT_FALSE(candidate->suspected_embedded_data);
    EXPECT_TRUE(candidate->from_post_return_heuristic);
}

TEST(FunctionAnalyzerV0199Test, MarksLongPostReturnDataCandidateForExclusion) {
    std::vector<mips::DecodedInstruction> code;
    code.push_back(mips::R5900Decoder::Decode(0x00100000u, 0x03E00008u)); // JR $ra
    code.push_back(mips::R5900Decoder::Decode(0x00100004u, 0x00000000u)); // delay slot
    code.push_back(mips::R5900Decoder::Decode(0x00100008u, 0x24080001u)); // candidate sequence
    code.push_back(mips::R5900Decoder::Decode(0x0010000Cu, 0x24090002u));
    code.push_back(mips::R5900Decoder::Decode(0x00100010u, 0x240A0003u));
    code.push_back(mips::R5900Decoder::Decode(0x00100014u, 0x01EED0BEu)); // data-like words
    code.push_back(mips::R5900Decoder::Decode(0x00100018u, 0x01EEDC8Bu));
    for (GuestAddress pc = 0x0010001Cu; pc < 0x00100200u; pc += 4u) {
        code.push_back(mips::R5900Decoder::Decode(pc, 0x00000000u));
    }
    code.push_back(mips::R5900Decoder::Decode(0x00100200u, 0x03E00008u));
    const auto db = analysis::FunctionAnalyzer::Analyze(
        0x00100000u, code, {{0x00100200u, "next_symbol"}});
    const auto candidate = std::find_if(db.functions.begin(), db.functions.end(),
        [](const auto& fn) { return fn.start_pc == 0x00100008u; });
    ASSERT_NE(candidate, db.functions.end());
    EXPECT_TRUE(candidate->suspected_embedded_data);
    EXPECT_TRUE(candidate->from_post_return_heuristic);
}
