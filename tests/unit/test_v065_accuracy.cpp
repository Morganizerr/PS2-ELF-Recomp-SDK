#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace ps2sdk;

// Builds a PS2 ELF32 where a single PT_LOAD|PF_R|PF_X segment covers BOTH:
//   - .text   (0x00100000, SHF_ALLOC | SHF_EXECINSTR) with valid instructions
//   - .rodata (0x00100010, SHF_ALLOC only) containing bogus non-code words
std::vector<u8> BuildMixedTextAndRodataElf(bool strip_sections) {
    using namespace ps2sdk::elf;
    using namespace ps2sdk::test;

    std::vector<u8> buf;
    buf.resize(kElf32EhdrSize, 0);
    buf[EI_MAG0] = ELFMAG0;
    buf[EI_MAG1] = ELFMAG1;
    buf[EI_MAG2] = ELFMAG2;
    buf[EI_MAG3] = ELFMAG3;
    buf[EI_CLASS] = ELFCLASS32;
    buf[EI_DATA] = ELFDATA2LSB;
    buf[EI_VERSION] = EV_CURRENT;

    const std::vector<u32> text_words = {
        0x2408002Au,  // addiu $t0, $zero, 42
        0x03E00008u,  // jr $ra
        0x00000000u,  // nop
        0x00000000u,  // nop
    };
    const std::vector<u32> rodata_words = {
        0xFC000000u,  // invalid primary opcode 0x3F? No, 0x3F is SD; use 0x34 (0xD0000000)
        0xD0000000u,  // invalid primary opcode 0x34
        0xD4000000u,  // invalid primary opcode 0x35
        0xEC000000u,  // invalid primary opcode 0x3B
    };

    const u32 phoff = static_cast<u32>(buf.size());
    const u32 payload_off = phoff + static_cast<u32>(kElf32PhdrSize);
    const u32 text_vaddr = 0x00100000u;
    const u32 text_size = static_cast<u32>(text_words.size() * 4);
    const u32 rodata_vaddr = text_vaddr + text_size;
    const u32 rodata_size = static_cast<u32>(rodata_words.size() * 4);
    const u32 seg_size = text_size + rodata_size;

    // Single PT_LOAD | PF_R | PF_X covering both .text and .rodata
    AppendLe32(buf, PT_LOAD);
    AppendLe32(buf, payload_off);
    AppendLe32(buf, text_vaddr);
    AppendLe32(buf, text_vaddr);
    AppendLe32(buf, seg_size);
    AppendLe32(buf, seg_size);
    AppendLe32(buf, PF_R | PF_X);
    AppendLe32(buf, 0x10);

    for (u32 w : text_words) AppendLe32(buf, w);
    for (u32 w : rodata_words) AppendLe32(buf, w);

    u32 shoff = 0;
    u16 shnum = 0;
    u16 shstrndx = 0;

    if (!strip_sections) {
        const u32 shstr_off = static_cast<u32>(buf.size());
        const std::string shstr("\0.text\0.rodata\0.shstrtab\0", 25);
        buf.insert(buf.end(), shstr.begin(), shstr.end());

        shoff = static_cast<u32>(buf.size());
        auto add_shdr = [&](u32 name, u32 type, u32 flags, u32 addr, u32 off, u32 size) {
            AppendLe32(buf, name);
            AppendLe32(buf, type);
            AppendLe32(buf, flags);
            AppendLe32(buf, addr);
            AppendLe32(buf, off);
            AppendLe32(buf, size);
            AppendLe32(buf, 0);
            AppendLe32(buf, 0);
            AppendLe32(buf, 4);
            AppendLe32(buf, 0);
        };
        add_shdr(0, SHT_NULL, 0, 0, 0, 0);
        add_shdr(1, SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, text_vaddr, payload_off, text_size);
        add_shdr(7, SHT_PROGBITS, SHF_ALLOC, rodata_vaddr, payload_off + text_size, rodata_size);
        add_shdr(15, SHT_STRTAB, 0, 0, shstr_off, static_cast<u32>(shstr.size()));
        shnum = 4;
        shstrndx = 3;
    }

    WriteLe16At(buf, 16, ET_EXEC);
    WriteLe16At(buf, 18, EM_MIPS);
    WriteLe32At(buf, 20, EV_CURRENT);
    WriteLe32At(buf, 24, text_vaddr);
    WriteLe32At(buf, 28, phoff);
    WriteLe32At(buf, 32, shoff);
    WriteLe32At(buf, 36, EF_MIPS_ARCH_3 | EF_MIPS_MACH_5900);
    WriteLe16At(buf, 40, static_cast<u16>(kElf32EhdrSize));
    WriteLe16At(buf, 42, static_cast<u16>(kElf32PhdrSize));
    WriteLe16At(buf, 44, 1);
    WriteLe16At(buf, 46, static_cast<u16>(kElf32ShdrSize));
    WriteLe16At(buf, 48, shnum);
    WriteLe16At(buf, 50, shstrndx);
    return buf;
}

TEST(V065Accuracy, ElfPrefersExecSectionsOverPtLoadAndExcludesRodata) {
    const auto elf_bytes = BuildMixedTextAndRodataElf(/*strip_sections=*/false);
    const auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, "mixed.elf");
    ASSERT_TRUE(analysis.Ok());
    ASSERT_EQ(analysis.Value().executable_regions.size(), 1u);
    const auto& reg = analysis.Value().executable_regions[0];
    EXPECT_EQ(reg.confidence, elf::CodeConfidence::ConfirmedCode);
    EXPECT_TRUE(reg.from_section_header);
    EXPECT_EQ(reg.source_name, ".text");
    EXPECT_EQ(reg.file_size, 16u);
    EXPECT_EQ(analysis.Value().excluded_data_regions.size(), 1u);
    EXPECT_EQ(analysis.Value().excluded_data_bytes, 16u);

    const auto recomp = recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
    ASSERT_TRUE(recomp.Ok());
    EXPECT_EQ(recomp.Value().unsupported_instructions, 0u);
    EXPECT_EQ(recomp.Value().confirmed_unsupported, 0u);
    EXPECT_EQ(recomp.Value().excluded_data_regions, 1u);
    EXPECT_EQ(recomp.Value().excluded_data_bytes, 16u);
    EXPECT_NE(recomp.Value().cpp_source.find("Static Recompiler v0.6.5"), std::string::npos);
}

TEST(V065Accuracy, StrippedElfFallsBackToProbableCode) {
    const auto elf_bytes = BuildMixedTextAndRodataElf(/*strip_sections=*/true);
    const auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, "stripped.elf");
    ASSERT_TRUE(analysis.Ok());
    ASSERT_EQ(analysis.Value().executable_regions.size(), 1u);
    EXPECT_EQ(analysis.Value().executable_regions[0].confidence, elf::CodeConfidence::ProbableCode);
    EXPECT_FALSE(analysis.Value().executable_regions[0].from_section_header);

    const auto recomp = recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
    ASSERT_TRUE(recomp.Ok());
    EXPECT_EQ(recomp.Value().confirmed_unsupported, 0u);
    EXPECT_GE(recomp.Value().probable_unsupported, 3u);
    EXPECT_EQ(recomp.Value().probable_unsupported, recomp.Value().unsupported_instructions);
    for (const auto& rec : recomp.Value().unsupported_report) {
        EXPECT_EQ(rec.confidence, elf::CodeConfidence::ProbableCode);
        EXPECT_EQ(rec.count, 1u);
    }
}

TEST(V065Accuracy, SdlSdrDecodeDisasmAndRoundTripAllAlignments) {
    // SDL $t0, 7($a0): op=0x2C, rs=4, rt=8, imm=7
    const u32 sdl_raw = (0x2Cu << 26) | (4u << 21) | (8u << 16) | 7u;
    // SDR $t0, 0($a0): op=0x2D, rs=4, rt=8, imm=0
    const u32 sdr_raw = (0x2Du << 26) | (4u << 21) | (8u << 16) | 0u;
    // LDL $t1, 7($a0): op=0x1A, rs=4, rt=9, imm=7
    const u32 ldl_raw = (0x1Au << 26) | (4u << 21) | (9u << 16) | 7u;
    // LDR $t1, 0($a0): op=0x1B, rs=4, rt=9, imm=0
    const u32 ldr_raw = (0x1Bu << 26) | (4u << 21) | (9u << 16) | 0u;

    const auto sdl_dec = mips::R5900Decoder::Decode(0x1000, sdl_raw);
    const auto sdr_dec = mips::R5900Decoder::Decode(0x1004, sdr_raw);
    EXPECT_EQ(sdl_dec.opcode, mips::Opcode::Sdl);
    EXPECT_TRUE(sdl_dec.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(sdl_dec), "sdl $t0, 7($a0)");
    EXPECT_EQ(sdr_dec.opcode, mips::Opcode::Sdr);
    EXPECT_TRUE(sdr_dec.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(sdr_dec), "sdr $t0, 0($a0)");

    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(sdl_dec).find("ee.ExecSdl"), std::string::npos);
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(sdr_dec).find("ee.ExecSdr"), std::string::npos);

    const u64 kVal = 0x1122334455667788ull;
    for (u32 offset = 0; offset < 8; ++offset) {
        ee::EeRuntime ee;
        const GuestAddress base = 0x00100100u + offset;
        ee.SetGprU32(4, base);
        ee.SetGprU64(8, kVal);
        ee.SetGprU64(9, 0xDEADBEEFDEADBEEFull);

        // Poison surrounding memory
        ee.Write64(0x00100100u, 0xAA00AA00AA00AA00ull);
        ee.Write64(0x00100108u, 0xBB00BB00BB00BB00ull);

        ASSERT_TRUE(ee.StepInterpreter(0x1000, sdl_raw));
        ASSERT_TRUE(ee.StepInterpreter(0x1004, sdr_raw));
        ASSERT_TRUE(ee.StepInterpreter(0x1008, ldl_raw));
        ASSERT_TRUE(ee.StepInterpreter(0x100C, ldr_raw));
        EXPECT_EQ(ee.GetGprU64(9), kVal) << "Failed at alignment offset " << offset;
    }
}

TEST(V065Accuracy, RegimmMtsabAndMtsahSemanticsAndSnapshot) {
    // MTSAB $a0, 5: op=0x01 (REGIMM), rs=4, rt=0x18, imm=5
    const u32 mtsab_raw = (0x01u << 26) | (4u << 21) | (0x18u << 16) | 5u;
    // MTSAH $a0, 3: op=0x01 (REGIMM), rs=4, rt=0x19, imm=3
    const u32 mtsah_raw = (0x01u << 26) | (4u << 21) | (0x19u << 16) | 3u;

    const auto d_b = mips::R5900Decoder::Decode(0x1000, mtsab_raw);
    const auto d_h = mips::R5900Decoder::Decode(0x1004, mtsah_raw);
    EXPECT_EQ(d_b.opcode, mips::Opcode::Mtsab);
    EXPECT_TRUE(d_b.is_supported);
    EXPECT_FALSE(d_b.is_branch);
    EXPECT_FALSE(d_b.has_delay_slot);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(d_b), "mtsab $a0, 5");

    EXPECT_EQ(d_h.opcode, mips::Opcode::Mtsah);
    EXPECT_TRUE(d_h.is_supported);
    EXPECT_FALSE(d_h.is_branch);
    EXPECT_FALSE(d_h.has_delay_slot);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(d_h), "mtsah $a0, 3");

    ee::EeRuntime ee;
    ee.SetGprU64(4, 0x0A);  // 0xA ^ 0x5 = 0xF -> 15 * 8 = 120
    ASSERT_TRUE(ee.StepInterpreter(0x1000, mtsab_raw));
    EXPECT_EQ(ee.GetSa(), 120u);

    const auto snap = ee.SaveState(/*include_ram=*/false);
    ee.Reset();
    EXPECT_EQ(ee.GetSa(), 0u);
    ASSERT_TRUE(ee.LoadState(snap));
    EXPECT_EQ(ee.GetSa(), 120u);

    ee.SetGprU64(4, 0x05);  // (0x5 ^ 0x3) & 0x7 = 6 -> 6 * 16 = 96
    ASSERT_TRUE(ee.StepInterpreter(0x1004, mtsah_raw));
    EXPECT_EQ(ee.GetSa(), 96u);
}

TEST(V065Accuracy, MmiCop2AndCop1DifferentialCheck) {
    ee::EeRuntime ee;
    // Verify COP1 ADD.S / C.LT.S
    ee.SetFpr(2, 1.5f);
    ee.SetFpr(4, 2.25f);
    const u32 add_s = (0x11u << 26) | (0x10u << 21) | (4u << 16) | (2u << 11) | (6u << 6) | 0x00u;
    ASSERT_TRUE(ee.StepInterpreter(0x2000, add_s));
    EXPECT_FLOAT_EQ(ee.GetFpr(6), 3.75f);

    const u32 clt_s = (0x11u << 26) | (0x10u << 21) | (4u << 16) | (2u << 11) | 0x34u;
    ASSERT_TRUE(ee.StepInterpreter(0x2004, clt_s));
    EXPECT_TRUE(ee.GetFpuCond());

    // Verify MMI PADDW (op=0x1C, funct=0x08, sa=0x00)
    ee.SetGpr128(4, {0x0000000100000002ull, 0x0000000300000004ull});
    ee.SetGpr128(5, {0x0000000A00000014ull, 0x0000001E00000028ull});
    const u32 paddw = (0x1Cu << 26) | (4u << 21) | (5u << 16) | (6u << 11) | (0x00u << 6) | 0x08u;
    ASSERT_TRUE(ee.StepInterpreter(0x2008, paddw));
    const auto res = ee.GetGpr128(6);
    EXPECT_EQ(res.lo, 0x0000000B00000016ull);
    EXPECT_EQ(res.hi, 0x000000210000002Cull);

    // Verify COP2 VF00 hardwired {0,0,0,1.0f} via QMFC2
    const u32 qmfc2 = (0x12u << 26) | (0x01u << 21) | (7u << 16) | (0u << 11);
    ASSERT_TRUE(ee.StepInterpreter(0x200C, qmfc2));
    const auto vf00 = ee.GetGpr128(7);
    EXPECT_EQ(vf00.lo, 0ull);
    u32 w_bits = 0;
    const float one = 1.0f;
    std::memcpy(&w_bits, &one, sizeof(w_bits));
    EXPECT_EQ(vf00.hi, static_cast<u64>(w_bits) << 32);
}

}  // namespace
