#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

#include <cstring>

namespace {

using namespace ps2sdk;

TEST(V066MmiFpu, RealLogCop1MsubSMaddSMaxSMinS) {
    // Real encoding from user's extracted_boot2.elf log: 0x4600101d = msub.s $f0, $f2, $f0
    const auto d_msub = mips::R5900Decoder::Decode(0x00100000u, 0x4600101du);
    EXPECT_EQ(d_msub.opcode, mips::Opcode::MsubS);
    EXPECT_TRUE(d_msub.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(d_msub), "msub.s $f0, $f2, $f0");

    ee::EeRuntime ee;
    ee.SetFpuAcc(10.0f);
    ee.SetFpr(2, 3.0f);
    ee.SetFpr(0, 2.0f);
    ASSERT_TRUE(ee.StepInterpreter(0x00100000u, 0x4600101du));
    EXPECT_FLOAT_EQ(ee.GetFpr(0), 4.0f);  // 10.0 - 3.0 * 2.0

    // MADD.S $f4, $f2, $f6 (funct=0x1C)
    const u32 madd_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | (4u << 6) | 0x1Cu;
    ee.SetFpr(6, 5.0f);
    ASSERT_TRUE(ee.StepInterpreter(0x00100004u, madd_raw));
    EXPECT_FLOAT_EQ(ee.GetFpr(4), 25.0f);  // 10.0 + 3.0 * 5.0

    // SUBA.S, MULA.S, MADDA.S, MSUBA.S
    const u32 suba_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | 0x19u;
    ASSERT_TRUE(ee.StepInterpreter(0x00100008u, suba_raw));
    EXPECT_FLOAT_EQ(ee.GetFpuAcc(), -2.0f);  // 3.0 - 5.0

    const u32 mula_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | 0x1Au;
    ASSERT_TRUE(ee.StepInterpreter(0x0010000Cu, mula_raw));
    EXPECT_FLOAT_EQ(ee.GetFpuAcc(), 15.0f);  // 3.0 * 5.0

    const u32 madda_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | 0x1Eu;
    ASSERT_TRUE(ee.StepInterpreter(0x00100010u, madda_raw));
    EXPECT_FLOAT_EQ(ee.GetFpuAcc(), 30.0f);  // 15.0 + 15.0

    const u32 msuba_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | 0x1Fu;
    ASSERT_TRUE(ee.StepInterpreter(0x00100014u, msuba_raw));
    EXPECT_FLOAT_EQ(ee.GetFpuAcc(), 15.0f);  // 30.0 - 15.0

    // MAX.S / MIN.S
    const u32 max_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | (8u << 6) | 0x28u;
    const u32 min_raw = (0x11u << 26) | (0x10u << 21) | (6u << 16) | (2u << 11) | (9u << 6) | 0x29u;
    ASSERT_TRUE(ee.StepInterpreter(0x00100018u, max_raw));
    ASSERT_TRUE(ee.StepInterpreter(0x0010001Cu, min_raw));
    EXPECT_FLOAT_EQ(ee.GetFpr(8), 5.0f);
    EXPECT_FLOAT_EQ(ee.GetFpr(9), 3.0f);

    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(d_msub).find("GetFpuAcc()"), std::string::npos);
}

TEST(V066MmiFpu, RealLogMmi0Mmi1AndMmiShiftsDecodeAndExecute) {
    // Exact encodings from user's log
    const u32 kRealOps[] = {
        0x71286488u,  // pextlw
        0x71286ca8u,  // pextuw
        0x710341e8u,  // pminh
        0x710041c8u,  // pmaxh
        0x71284ec8u,  // ppacb
        0x712856e8u,  // qfsrv
        0x700a4688u,  // pextlb
        0x700a4ea8u,  // pextub
        0x7019cbf6u,  // psrlh
        0x700b53f7u,  // psrah
    };
    for (u32 raw : kRealOps) {
        const auto d = mips::R5900Decoder::Decode(0x00107000u, raw);
        EXPECT_TRUE(d.is_supported) << "Encoding 0x" << std::hex << raw << " still unsupported: " << d.note;
        EXPECT_EQ(recompiler::StaticRecompiler::TranslateInstruction(d).find("HandleUnsupported"), std::string::npos);
    }

    ee::EeRuntime ee;
    // PEXTLB $t0, $zero, $t2 (0x700a4688): zero-extends lower 8 bytes of $t2 into 8 halfwords
    ee.SetGpr128(10, {0x0706050403020100ull, 0x0F0E0D0C0B0A0908ull});
    ASSERT_TRUE(ee.StepInterpreter(0x001073f4u, 0x700a4688u));
    EXPECT_EQ(ee.GetGpr128(8).lo, 0x0003000200010000ull);
    EXPECT_EQ(ee.GetGpr128(8).hi, 0x0007000600050004ull);

    // PEXTUB $t1, $zero, $t2 (0x700a4ea8): zero-extends upper 8 bytes of $t2 into 8 halfwords
    ASSERT_TRUE(ee.StepInterpreter(0x001073f8u, 0x700a4ea8u));
    EXPECT_EQ(ee.GetGpr128(9).lo, 0x000B000A00090008ull);
    EXPECT_EQ(ee.GetGpr128(9).hi, 0x000F000E000D000Cull);

    // PEXTLW $t4, $t1, $t0 (0x71286488)
    ee.SetGpr128(8, {0x2222222211111111ull, 0x4444444433333333ull});
    ee.SetGpr128(9, {0xBBBBBBBBAAAAAAAAull, 0xDDDDDDDDCCCCCCCCull});
    ASSERT_TRUE(ee.StepInterpreter(0x0010324cu, 0x71286488u));
    EXPECT_EQ(ee.GetGpr128(12).lo, 0xAAAAAAAA11111111ull);
    EXPECT_EQ(ee.GetGpr128(12).hi, 0xBBBBBBBB22222222ull);

    // QFSRV with SA=16 (bytes)
    ee.SetSa(16u);
    ASSERT_TRUE(ee.StepInterpreter(0x001073f0u, 0x712856e8u));  // qfsrv $t2, $t1, $t0
    EXPECT_EQ(ee.GetGpr128(10).lo, 0x3333222222221111ull);

    // PSRLH $t9, $t9, 15 (0x7019cbf6)
    ee.SetGpr128(25, {0x80000001FFFF0000ull, 0x7FFF80010000FFFFull});
    ASSERT_TRUE(ee.StepInterpreter(0x001074e4u, 0x7019cbf6u));
    EXPECT_EQ(ee.GetGpr128(25).lo, 0x0001000000010000ull);
    EXPECT_EQ(ee.GetGpr128(25).hi, 0x0000000100000001ull);

    // PSRAH $t2, $t3, 15 (0x700b53f7)
    ee.SetGpr128(11, {0x80000001FFFF7FFFull, 0x000080017FFF0000ull});
    ASSERT_TRUE(ee.StepInterpreter(0x00107604u, 0x700b53f7u));
    EXPECT_EQ(ee.GetGpr128(10).lo, 0xFFFF0000FFFF0000ull);
    EXPECT_EQ(ee.GetGpr128(10).hi, 0x0000FFFF00000000ull);
}

TEST(V066MmiFpu, SaturatingAndCompareMmi) {
    ee::EeRuntime ee;
    // PADDSW: op=0x1C, rs=4, rt=5, rd=6, sa=0x10, funct=0x08
    const u32 paddsw = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (6u << 11) | (0x10u << 6) | 0x08u;
    ee.SetGpr128(4, {0x7FFFFFFF80000000ull, 0x0000000500000000ull});
    ee.SetGpr128(5, {0x00000001FFFFFFFFull, 0x0000000300000000ull});
    ASSERT_TRUE(ee.StepInterpreter(0x00108000u, paddsw));
    EXPECT_EQ(ee.GetGpr128(6).lo, 0x7FFFFFFF80000000ull);  // clamped!
    EXPECT_EQ(ee.GetGpr128(6).hi, 0x0000000800000000ull);

    // PCGTW: op=0x1C, rs=4, rt=5, rd=7, sa=0x02, funct=0x08
    const u32 pcgtw = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (7u << 11) | (0x02u << 6) | 0x08u;
    ASSERT_TRUE(ee.StepInterpreter(0x00108004u, pcgtw));
    EXPECT_EQ(ee.GetGpr128(7).lo, 0xFFFFFFFF00000000ull);
    EXPECT_EQ(ee.GetGpr128(7).hi, 0xFFFFFFFF00000000ull);
}

}  // namespace
