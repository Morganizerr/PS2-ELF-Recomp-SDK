#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {

using namespace ps2sdk;

TEST(V068Vnop, DecodesDisassemblesAndExecutesVnopAndVwaitq) {
    // Real encodings from user's extracted_boot2.elf log
    const auto d_vnop = mips::R5900Decoder::Decode(0x001031d8u, 0x4A0002FFu);
    const auto d_vwaitq = mips::R5900Decoder::Decode(0x001031d0u, 0x4A0003BFu);

    EXPECT_EQ(d_vnop.opcode, mips::Opcode::Vnop);
    EXPECT_TRUE(d_vnop.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(d_vnop), "vnop");
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(d_vnop).find("vnop"), std::string::npos);

    EXPECT_EQ(d_vwaitq.opcode, mips::Opcode::Vwaitq);
    EXPECT_TRUE(d_vwaitq.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(d_vwaitq), "vwaitq");
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(d_vwaitq).find("vwaitq"), std::string::npos);

    ee::EeRuntime ee;
    EXPECT_TRUE(ee.StepInterpreter(0x001031d8u, 0x4A0002FFu));
    EXPECT_TRUE(ee.StepInterpreter(0x001031d0u, 0x4A0003BFu));
    EXPECT_EQ(ee.UnsupportedTrapCount(), 0u);
}

}  // namespace
