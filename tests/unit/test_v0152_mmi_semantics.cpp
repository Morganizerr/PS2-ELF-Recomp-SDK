#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {
using namespace ps2sdk;

u32 Mmi(u8 rs, u8 rt, u8 rd, u8 sa, u8 funct) {
    return (0x1Cu << 26) | (static_cast<u32>(rs) << 21) |
           (static_cast<u32>(rt) << 16) | (static_cast<u32>(rd) << 11) |
           (static_cast<u32>(sa) << 6) | funct;
}

TEST(V0152MmiSemantics, PabswClampsSignedMinimumAcrossAllLanes) {
    ee::EeRuntime ee;
    ee.SetGpr128(4, {0xFFFFFFFF80000000ull, 0x0000000180000000ull});
    const u32 raw = Mmi(0, 4, 6, 1, 0x28);
    const auto decoded = mips::R5900Decoder::Decode(0x1000, raw);
    ASSERT_EQ(decoded.opcode, mips::Opcode::Pabsw);
    ASSERT_TRUE(ee.StepInterpreter(0x1000, raw));
    const auto result = ee.GetGpr128(6);
    EXPECT_EQ(result.lo, 0x000000017FFFFFFFull);
    EXPECT_EQ(result.hi, 0x000000017FFFFFFFull);
}

TEST(V0152MmiSemantics, PadsbhSubtractsLowHalfwordsAndAddsHighHalfwords) {
    ee::EeRuntime ee;
    ee.SetGpr128(4, {0x0004000300020001ull, 0x0008000700060005ull});
    ee.SetGpr128(5, {0x0001000100010001ull, 0x0001000100010001ull});
    const u32 raw = Mmi(4, 5, 7, 4, 0x28);
    ASSERT_TRUE(ee.StepInterpreter(0x1000, raw));
    const auto result = ee.GetGpr128(7);
    EXPECT_EQ(result.lo, 0x0003000200010000ull);
    EXPECT_EQ(result.hi, 0x0009000800070006ull);
}

TEST(V0152MmiSemantics, Pext5AndPpac5RoundTripPackedColorFields) {
    ee::EeRuntime ee;
    ee.SetGpr128(4, {0x000000000000FFFFull, 0x0000000000001234ull});
    ASSERT_TRUE(ee.StepInterpreter(0x1000, Mmi(0, 4, 8, 0x1E, 0x08)));
    ASSERT_TRUE(ee.StepInterpreter(0x1004, Mmi(0, 8, 9, 0x1F, 0x08)));
    const auto result = ee.GetGpr128(9);
    EXPECT_EQ(static_cast<u32>(result.lo), 0xFFFFu);
    EXPECT_EQ(static_cast<u32>(result.hi), 0x1234u);
}

TEST(V0152MmiSemantics, StaticEmitterUsesInterpreterFallbackForImplementedExtendedOps) {
    const auto decoded = mips::R5900Decoder::Decode(0x12345678, Mmi(0, 4, 6, 1, 0x28));
    const auto emitted = recompiler::StaticRecompiler::TranslateInstruction(decoded);
    EXPECT_NE(emitted.find("StepInterpreter(0x12345678,"), std::string::npos);
    EXPECT_EQ(emitted.find("HandleUnsupported"), std::string::npos);
}

TEST(V0156MmiSemantics, PmaddwAccumulatesBothWordPipelinesAndWritesInterleavedResult) {
    ee::EeRuntime ee;
    ee.SetGpr128(10, {0x0000000000000001ull, 0x0000000000000002ull});
    ee.SetGpr128(11, {0x0000000000000003ull, 0x0000000000000004ull});
    ASSERT_TRUE(ee.StepInterpreter(0x2000, Mmi(10, 0, 0, 0x08, 0x29))); // PMTHI
    ASSERT_TRUE(ee.StepInterpreter(0x2004, Mmi(11, 0, 0, 0x09, 0x29))); // PMTLO
    ee.SetGpr128(1, {0x0000000000000005ull, 0x0000000000000006ull});
    ee.SetGpr128(2, {0x0000000000000007ull, 0x0000000000000008ull});
    const u32 raw = Mmi(1, 2, 3, 0x00, 0x09);
    ASSERT_EQ(mips::R5900Decoder::Decode(0x2008, raw).opcode, mips::Opcode::Pmaddw);
    ASSERT_TRUE(ee.StepInterpreter(0x2008, raw));
    const auto result = ee.GetGpr128(3);
    EXPECT_EQ(static_cast<u32>(result.lo), 38u);  // 1:3 accumulator + 5*7
    EXPECT_EQ(static_cast<u32>(result.lo >> 32), 1u);
    EXPECT_EQ(static_cast<u32>(result.hi), 52u);  // 2:4 accumulator + 6*8
    EXPECT_EQ(static_cast<u32>(result.hi >> 32), 2u);
}

TEST(V0156MmiSemantics, PmaddhUpdatesAllEightHalfwordAccumulatorLanes) {
    ee::EeRuntime ee;
    ee.SetGpr128(1, {0x0004000300020001ull, 0x0008000700060005ull});
    ee.SetGpr128(2, {0x0004000300020001ull, 0x0008000700060005ull});
    const u32 raw = Mmi(1, 2, 3, 0x10, 0x09);
    ASSERT_EQ(mips::R5900Decoder::Decode(0x2010, raw).opcode, mips::Opcode::Pmaddh);
    ASSERT_TRUE(ee.StepInterpreter(0x2010, raw));
    const auto result = ee.GetGpr128(3);
    EXPECT_EQ(static_cast<u32>(result.lo), 1u);
    EXPECT_EQ(static_cast<u32>(result.lo >> 32), 9u);
    EXPECT_EQ(static_cast<u32>(result.hi), 25u);
    EXPECT_EQ(static_cast<u32>(result.hi >> 32), 49u);
}

TEST(V0156MmiSemantics, PdivbwUsesSignedHalfwordDivisorForFourWordLanes) {
    ee::EeRuntime ee;
    ee.SetGpr128(1, {0x000000140000000Aull, 0xFFFFFFECFFFFFFF6ull});
    ee.SetGpr128(2, {0x0000000000000002ull, 0});
    const u32 raw = Mmi(1, 2, 3, 0x1D, 0x09);
    ASSERT_EQ(mips::R5900Decoder::Decode(0x2014, raw).opcode, mips::Opcode::Pdivbw);
    ASSERT_TRUE(ee.StepInterpreter(0x2014, raw));
    const auto result = ee.GetGpr128(3);
    EXPECT_EQ(static_cast<u32>(result.lo), 5u);
    EXPECT_EQ(static_cast<u32>(result.lo >> 32), 0u);
    EXPECT_EQ(static_cast<u32>(result.hi), 0xFFFFFFFBu);
    EXPECT_EQ(static_cast<u32>(result.hi >> 32), 0u);
}


TEST(V0156MmiSemantics, PmulthWritesEightSignedHalfwordProductsToHiLo) {
    ee::EeRuntime ee;
    ee.SetGpr128(1, {0x0004000300020001ull, 0x0008000700060005ull});
    ee.SetGpr128(2, {0x0004000300020001ull, 0x0008000700060005ull});
    const u32 raw = Mmi(1, 2, 3, 0x1C, 0x09);
    ASSERT_EQ(mips::R5900Decoder::Decode(0x2020, raw).opcode, mips::Opcode::Pmulth);
    ASSERT_TRUE(ee.StepInterpreter(0x2020, raw));
    const auto result = ee.GetGpr128(3);
    EXPECT_EQ(static_cast<u32>(result.lo), 1u);
    EXPECT_EQ(static_cast<u32>(result.lo >> 32), 9u);
    EXPECT_EQ(static_cast<u32>(result.hi), 25u);
    EXPECT_EQ(static_cast<u32>(result.hi >> 32), 49u);
}

TEST(V0156MmiSemantics, PhmsbhWritesDifferenceAndComplementedOddProducts) {
    ee::EeRuntime ee;
    ee.SetGpr128(1, {0x0004000300020001ull, 0x0008000700060005ull});
    ee.SetGpr128(2, {0x0004000300020001ull, 0x0008000700060005ull});
    const u32 raw = Mmi(1, 2, 3, 0x15, 0x09);
    ASSERT_EQ(mips::R5900Decoder::Decode(0x2024, raw).opcode, mips::Opcode::Phmsbh);
    ASSERT_TRUE(ee.StepInterpreter(0x2024, raw));
    const auto result = ee.GetGpr128(3);
    EXPECT_EQ(static_cast<u32>(result.lo), 3u);
    EXPECT_EQ(static_cast<u32>(result.lo >> 32), 7u);
    EXPECT_EQ(static_cast<u32>(result.hi), 11u);
    EXPECT_EQ(static_cast<u32>(result.hi >> 32), 15u);
}

} // namespace

TEST(V0157Cop0Semantics, ExceptionInDelaySlotSetsEpcAndCauseBd) {
    ee::EeRuntime runtime;
    const u32 beq_zero_zero = (0x04u << 26) | 1u;
    ASSERT_TRUE(runtime.StepInterpreter(0x1000u, beq_zero_zero));
    ASSERT_TRUE(runtime.IsInDelaySlot());
    ASSERT_TRUE(runtime.StepInterpreter(0x1004u, 0x0000000Du)); // BREAK
    EXPECT_EQ(runtime.GetCop0(14), 0x1000u);
    EXPECT_NE(runtime.GetCop0(13) & 0x80000000u, 0u);
    EXPECT_NE(runtime.GetCop0(12) & (1u << 1), 0u);
    EXPECT_FALSE(runtime.IsBranchPending());
}

TEST(V0157Cop0Semantics, EretClearsExlAndReturnsToEpc) {
    ee::EeRuntime runtime;
    runtime.SetCop0(12, 1u << 1);
    runtime.SetCop0(14, 0x00123400u);
    ASSERT_TRUE(runtime.StepInterpreter(0x2000u, 0x42000018u));
    EXPECT_EQ(runtime.GetPc(), 0x00123400u);
    EXPECT_EQ(runtime.GetCop0(12) & (1u << 1), 0u);
}

TEST(V0157Cop0Semantics, EretUsesErrorEpcWhenErlIsSet) {
    ee::EeRuntime runtime;
    runtime.SetCop0(12, 1u << 2);
    runtime.SetCop0(30, 0xBFC00000u);
    ASSERT_TRUE(runtime.StepInterpreter(0x3000u, 0x42000018u));
    EXPECT_EQ(runtime.GetPc(), 0xBFC00000u);
    EXPECT_EQ(runtime.GetCop0(12) & (1u << 2), 0u);
}

TEST(V0162MmiPmfhl, DecodesAndMovesAllFourLowWordPipelineLanes) {
    ee::EeRuntime ee;
    ee.SetGpr128(4, {0x0000000200000001ull, 0x0000000400000003ull});
    ASSERT_TRUE(ee.StepInterpreter(0x3000, Mmi(4, 0, 0, 0x08, 0x29))); // PMTHI
    ASSERT_TRUE(ee.StepInterpreter(0x3004, Mmi(4, 0, 0, 0x09, 0x29))); // PMTLO
    const auto decoded = mips::R5900Decoder::Decode(0x3008, Mmi(0, 0, 7, 0, 0x30));
    ASSERT_EQ(decoded.opcode, mips::Opcode::Pmfhl);
    ASSERT_TRUE(decoded.is_supported);
    ASSERT_TRUE(ee.StepInterpreter(0x3008, decoded.raw));
    const auto result = ee.GetGpr128(7);
    EXPECT_EQ(result.lo, 0x0000000100000001ull);
    EXPECT_EQ(result.hi, 0x0000000300000003ull);
}

TEST(V0162MmiPmfhl, PmthlWritesLowWordsWithoutClobberingHighWords) {
    ee::EeRuntime ee;
    ee.SetGpr128(4, {0xAAAAAAAA00000001ull, 0xBBBBBBBB00000002ull});
    ASSERT_TRUE(ee.StepInterpreter(0x3010, Mmi(4, 0, 0, 0x08, 0x29))); // PMTHI
    ASSERT_TRUE(ee.StepInterpreter(0x3014, Mmi(4, 0, 0, 0x09, 0x29))); // PMTLO
    ee.SetGpr128(5, {0x0000000300000004ull, 0x0000000500000006ull});
    const auto decoded = mips::R5900Decoder::Decode(0x3018, Mmi(5, 0, 0, 0, 0x31));
    ASSERT_EQ(decoded.opcode, mips::Opcode::Pmthl);
    ASSERT_TRUE(decoded.is_supported);
    ASSERT_TRUE(ee.StepInterpreter(0x3018, decoded.raw));
    const auto snap = ee.SaveState(false);
    EXPECT_EQ(snap.lo & 0xFFFFFFFFu, 4u);
    EXPECT_EQ(snap.hi & 0xFFFFFFFFu, 3u);
    EXPECT_EQ(snap.lo1 & 0xFFFFFFFFu, 6u);
    EXPECT_EQ(snap.hi1 & 0xFFFFFFFFu, 5u);
    EXPECT_EQ(snap.lo >> 32, 0xAAAAAAAAu);
    EXPECT_EQ(snap.hi >> 32, 0xAAAAAAAAu);
    EXPECT_EQ(snap.lo1 >> 32, 0xBBBBBBBBu);
    EXPECT_EQ(snap.hi1 >> 32, 0xBBBBBBBBu);
}

TEST(V0162MmiPmfhl, StaticRecompilerUsesInterpreterFallback) {
    const auto decoded = mips::R5900Decoder::Decode(0x3020, Mmi(0, 0, 7, 2, 0x30));
    ASSERT_TRUE(decoded.is_supported);
    const auto emitted = recompiler::StaticRecompiler::TranslateInstruction(decoded);
    EXPECT_NE(emitted.find("StepInterpreter(0x00003020,"), std::string::npos);
    EXPECT_EQ(emitted.find("HandleUnsupported"), std::string::npos);
}
