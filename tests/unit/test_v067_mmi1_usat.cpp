#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {

using namespace ps2sdk;

TEST(V067Mmi1Usat, DecodesRealScreenshotPaddubEncodings) {
    const u32 kRealPaddub[] = {
        0x70002628u,  // 1953x in user screenshot
        0x70402628u,  // 1527x
        0x70402e28u,  // 983x
        0x70008628u,  // 862x
        0x70401e28u,  // 808x
    };
    for (u32 raw : kRealPaddub) {
        const auto d = mips::R5900Decoder::Decode(0x00100000u, raw);
        EXPECT_EQ(d.opcode, mips::Opcode::Paddub);
        EXPECT_TRUE(d.is_supported);
        EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(d).find("ExecMmiUsat"), std::string::npos);
    }
}

TEST(V067Mmi1Usat, UnsignedSaturationClampsCorrectly) {
    ee::EeRuntime ee;
    // PADDUH $a2, $a0, $a1 (sa=0x14, funct=0x28)
    const u32 padduh = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (6u << 11) | (0x14u << 6) | 0x28u;
    // PSUBUH $a3, $a0, $a1 (sa=0x15, funct=0x28)
    const u32 psubuh = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (7u << 11) | (0x15u << 6) | 0x28u;
    ee.SetGpr128(4, {0xFFFF800000050000ull, 0x0001000200030004ull});
    ee.SetGpr128(5, {0x00019000000A0001ull, 0x0001000500030000ull});
    ASSERT_TRUE(ee.StepInterpreter(0x1000, padduh));
    EXPECT_EQ(ee.GetGpr128(6).lo, 0xFFFFFFFF000F0001ull);
    EXPECT_EQ(ee.GetGpr128(6).hi, 0x0002000700060004ull);
    ASSERT_TRUE(ee.StepInterpreter(0x1004, psubuh));
    EXPECT_EQ(ee.GetGpr128(7).lo, 0xFFFE000000000000ull);
    EXPECT_EQ(ee.GetGpr128(7).hi, 0x0000000000000004ull);

    // PADDUB $t0, $a0, $a1 (sa=0x18, funct=0x28)
    const u32 paddub = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (8u << 11) | (0x18u << 6) | 0x28u;
    // PSUBUB $t1, $a0, $a1 (sa=0x19, funct=0x28)
    const u32 psubub = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (9u << 11) | (0x19u << 6) | 0x28u;
    ee.SetGpr128(4, {0xFF00F01005010080ull, 0x0102030405060708ull});
    ee.SetGpr128(5, {0x01FF20000A020080ull, 0x050403020100FF01ull});
    ASSERT_TRUE(ee.StepInterpreter(0x1008, paddub));
    EXPECT_EQ(ee.GetGpr128(8).lo, 0xFFFFFF100F0300FFull);
    EXPECT_EQ(ee.GetGpr128(8).hi, 0x060606060606FF09ull);
    ASSERT_TRUE(ee.StepInterpreter(0x100C, psubub));
    EXPECT_EQ(ee.GetGpr128(9).lo, 0xFE00D01000000000ull);
    EXPECT_EQ(ee.GetGpr128(9).hi, 0x0000000204060007ull);
}

}  // namespace
