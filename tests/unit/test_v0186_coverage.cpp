#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {
using namespace ps2sdk;

u32 EncodeCop2(u8 rs, u8 rt, u8 fs, u8 lane) {
    return (0x12u << 26) | (static_cast<u32>(rs) << 21) |
           (static_cast<u32>(rt) << 16) | (static_cast<u32>(fs) << 11) |
           (static_cast<u32>(lane) << 6);
}

u32 EncodeMmi(u8 rs, u8 rt, u8 rd, u8 funct) {
    return (0x1Cu << 26) | (static_cast<u32>(rs) << 21) |
           (static_cast<u32>(rt) << 16) | (static_cast<u32>(rd) << 11) | funct;
}

TEST(V0186Decoder, RecognizesCop2ScalarTransfersAndMaddFamily) {
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1000, EncodeCop2(0, 3, 4, 2)).opcode,
              mips::Opcode::Mfc2);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1004, EncodeCop2(4, 3, 4, 2)).opcode,
              mips::Opcode::Mtc2);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1008, EncodeMmi(1, 2, 3, 0x00)).opcode,
              mips::Opcode::Madd);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x100C, EncodeMmi(1, 2, 3, 0x01)).opcode,
              mips::Opcode::Maddu);
}

TEST(V0186EeRuntime, Mfc2AndMtc2TransferSelectedVectorLane) {
    ee::EeRuntime runtime;
    runtime.SetCop2Vf(4, {0x2222222211111111ull, 0x4444444433333333ull});

    ASSERT_TRUE(runtime.StepInterpreter(0x2000, EncodeCop2(0, 5, 4, 2)));
    EXPECT_EQ(runtime.GetGprU32(5), 0x33333333u);

    runtime.SetGprU32(6, 0xAABBCCDDu);
    ASSERT_TRUE(runtime.StepInterpreter(0x2004, EncodeCop2(4, 6, 4, 1)));
    const auto vf = runtime.GetCop2Vf(4);
    EXPECT_EQ(vf.lo, 0xAABBCCDD11111111ull);
    EXPECT_EQ(vf.hi, 0x4444444433333333ull);
}

TEST(V0186EeRuntime, MaddAccumulatesSignedProductIntoHiLoAndWritesLowWord) {
    ee::EeRuntime runtime;
    runtime.SetGprU32(1, 7);
    runtime.SetGprU32(2, 9);
    runtime.SetHi(0);
    runtime.SetLo(5);
    ASSERT_TRUE(runtime.StepInterpreter(0x3000, EncodeMmi(1, 2, 3, 0x00)));
    EXPECT_EQ(runtime.GetLo(), 68u);
    EXPECT_EQ(runtime.GetHi(), 0u);
    EXPECT_EQ(runtime.GetGprU32(3), 68u);
}

TEST(V0186Recompiler, EmitsNativeHelpersForNewlySupportedInstructions) {
    const auto mfc2 = mips::R5900Decoder::Decode(0x4000, EncodeCop2(0, 5, 4, 2));
    const auto madd = mips::R5900Decoder::Decode(0x4004, EncodeMmi(1, 2, 3, 0x00));
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(mfc2).find("ExecMfc2"),
              std::string::npos);
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(madd).find("ExecMadd"),
              std::string::npos);
}

} // namespace
