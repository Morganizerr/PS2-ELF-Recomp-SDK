#include <gtest/gtest.h>

#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/dma/dma_controller.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/gif/gif_packet.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/profiler/perf_metrics.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "synthetic_elf_builder.hpp"

using namespace ps2sdk;

TEST(R5900DecoderTest, DecodesCoreAndMmiInstructions) {
    const auto addiu = mips::R5900Decoder::Decode(0x00100000u, 0x2408002Au);
    EXPECT_TRUE(addiu.is_supported);
    EXPECT_EQ(addiu.opcode, mips::Opcode::Addiu);
    EXPECT_EQ(addiu.rt, 8);
    EXPECT_EQ(addiu.imm, 42);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(addiu), "addiu $t0, $zero, 42");

    const auto jal = mips::R5900Decoder::Decode(0x00100000u, 0x0C040004u);
    EXPECT_TRUE(jal.is_branch);
    EXPECT_TRUE(jal.has_delay_slot);
    EXPECT_TRUE(jal.is_call);
    EXPECT_EQ(jal.target, 0x00100010u);

    const auto jr = mips::R5900Decoder::Decode(0x00100010u, 0x03E00008u);
    EXPECT_TRUE(jr.is_return);
    EXPECT_TRUE(jr.has_delay_slot);

    const u32 pand_raw = (0x1Cu << 26) | (9u << 21) | (10u << 16) | (8u << 11) | (0x12u << 6) | 0x09u;
    const auto pand = mips::R5900Decoder::Decode(0x00100014u, pand_raw);
    EXPECT_TRUE(pand.is_supported);
    EXPECT_EQ(pand.opcode, mips::Opcode::Pand);

    const auto bad = mips::R5900Decoder::Decode(0x00100018u, 0xF0000000u);
    EXPECT_FALSE(bad.is_supported);
}

TEST(R5900DecoderTest, DecodesAndDisassemblesRealGameCrt0Instructions) {
    // Words observed in real PS2 crt0 / commercial ELF (v0.4.0 target set)
    const auto padduw = mips::R5900Decoder::Decode(0x00100000u, 0x70000c28u);
    EXPECT_TRUE(padduw.is_supported);
    EXPECT_EQ(padduw.opcode, mips::Opcode::Padduw);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(padduw), "padduw $at, $zero, $zero");

    const auto sd = mips::R5900Decoder::Decode(0x00100004u, 0xffbf0000u);
    EXPECT_TRUE(sd.is_supported);
    EXPECT_EQ(sd.opcode, mips::Opcode::Sd);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(sd), "sd $ra, 0($sp)");

    const auto ld = mips::R5900Decoder::Decode(0x00100008u, 0xdfbf0000u);
    EXPECT_TRUE(ld.is_supported);
    EXPECT_EQ(ld.opcode, mips::Opcode::Ld);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(ld), "ld $ra, 0($sp)");

    const auto daddu = mips::R5900Decoder::Decode(0x0010000Cu, 0x0040202du);
    EXPECT_TRUE(daddu.is_supported);
    EXPECT_EQ(daddu.opcode, mips::Opcode::Daddu);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(daddu), "daddu $a0, $v0, $zero");

    const auto slti = mips::R5900Decoder::Decode(0x00100010u, 0x28820002u);
    EXPECT_TRUE(slti.is_supported);
    EXPECT_EQ(slti.opcode, mips::Opcode::Slti);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(slti), "slti $v0, $a0, 2");

    const auto beql = mips::R5900Decoder::Decode(0x00100014u, 0x50400005u);
    EXPECT_TRUE(beql.is_supported);
    EXPECT_TRUE(beql.is_branch_likely);
    EXPECT_EQ(beql.opcode, mips::Opcode::Beql);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(beql), "beql $v0, $zero, 0x0010002c");

    const auto sh = mips::R5900Decoder::Decode(0x00100018u, 0xa6110000u);
    EXPECT_TRUE(sh.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(sh), "sh $s1, 0($s0)");

    const auto ctc1 = mips::R5900Decoder::Decode(0x0010001Cu, 0x44c0f800u);
    EXPECT_TRUE(ctc1.is_supported);
    EXPECT_EQ(ctc1.opcode, mips::Opcode::Ctc1);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(ctc1), "ctc1 $zero, $31");

    const auto ei = mips::R5900Decoder::Decode(0x00100020u, 0x42000038u);
    EXPECT_TRUE(ei.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(ei), "ei");

    const auto di = mips::R5900Decoder::Decode(0x00100024u, 0x42000039u);
    EXPECT_TRUE(di.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(di), "di");

    const auto sync = mips::R5900Decoder::Decode(0x00100028u, 0x0000040fu);
    EXPECT_TRUE(sync.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(sync), "sync");

    const auto dsll32 = mips::R5900Decoder::Decode(0x0010002Cu, 0x0004203cu);
    EXPECT_TRUE(dsll32.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(dsll32), "dsll32 $a0, $a0, 0");

    const auto dsrl32 = mips::R5900Decoder::Decode(0x00100030u, 0x0004203eu);
    EXPECT_TRUE(dsrl32.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(dsrl32), "dsrl32 $a0, $a0, 0");

    const auto mtc1 = mips::R5900Decoder::Decode(0x00100034u, 0x44800000u);
    EXPECT_TRUE(mtc1.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(mtc1), "mtc1 $zero, $f0");

    const auto mthi = mips::R5900Decoder::Decode(0x00100038u, 0x00000011u);
    EXPECT_TRUE(mthi.is_supported);
    EXPECT_EQ(mips::R5900Decoder::Disassemble(mthi), "mthi $zero");
}

TEST(R5900DecoderTest, DecodesMips64MultiplyDivideInstructions) {
    const auto dmult = mips::R5900Decoder::Decode(0x00100000u, (8u << 21) | (9u << 16) | 0x1Cu);
    const auto dmultu = mips::R5900Decoder::Decode(0x00100004u, (8u << 21) | (9u << 16) | 0x1Du);
    const auto ddiv = mips::R5900Decoder::Decode(0x00100008u, (8u << 21) | (9u << 16) | 0x1Eu);
    const auto ddivu = mips::R5900Decoder::Decode(0x0010000Cu, (8u << 21) | (9u << 16) | 0x1Fu);
    EXPECT_TRUE(dmult.is_supported);
    EXPECT_TRUE(dmultu.is_supported);
    EXPECT_TRUE(ddiv.is_supported);
    EXPECT_TRUE(ddivu.is_supported);
    EXPECT_EQ(dmult.opcode, mips::Opcode::Dmult);
    EXPECT_EQ(dmultu.opcode, mips::Opcode::Dmultu);
    EXPECT_EQ(ddiv.opcode, mips::Opcode::Ddiv);
    EXPECT_EQ(ddivu.opcode, mips::Opcode::Ddivu);
}

TEST(EeRuntimeTest, ExecutesMips64MultiplyDivideInstructions) {
    ee::EeRuntime ee;
    ee.SetGprU64(8, 0xFFFFFFFFFFFFFFFFull);
    ee.SetGprU64(9, 2ull);
    EXPECT_TRUE(ee.StepInterpreter(0x00100000u, (8u << 21) | (9u << 16) | 0x1Du));
    EXPECT_EQ(ee.GetLo(), 0xFFFFFFFFFFFFFFFEull);
    EXPECT_EQ(ee.GetHi(), 1ull);

    ee.SetGprU64(8, static_cast<u64>(-100ll));
    ee.SetGprU64(9, 7ull);
    EXPECT_TRUE(ee.StepInterpreter(0x00100004u, (8u << 21) | (9u << 16) | 0x1Eu));
    EXPECT_EQ(static_cast<i64>(ee.GetLo()), -14ll);
    EXPECT_EQ(static_cast<i64>(ee.GetHi()), -2ll);
}

TEST(RecompilerAndCfgTest, GeneratesCppPreservingDelaySlotsAndNoSilentNop) {
    const auto elf_bytes = test::BuildValidSyntheticPs2Elf();
    const auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, "synthetic.elf");
    ASSERT_TRUE(analysis.Ok());
    ASSERT_TRUE(analysis.Value().valid_ps2_elf);

    const auto recomp = recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
    ASSERT_TRUE(recomp.Ok());
    EXPECT_EQ(recomp.Value().function_count, 1u);
    EXPECT_GT(recomp.Value().translated_instructions, 0u);
    EXPECT_NE(recomp.Value().cpp_source.find("ee.DispatchCall(0x00100010)"), std::string::npos);
    EXPECT_NE(recomp.Value().cpp_source.find("// delay slot"), std::string::npos);
    EXPECT_NE(recomp.Value().cpp_source.find("return;"), std::string::npos);

    // Branch-likely codegen puts delay slot inside the conditional block
    const auto beql = mips::R5900Decoder::Decode(0x00100014u, 0x50400005u);
    EXPECT_TRUE(beql.is_branch_likely);
    EXPECT_EQ(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x00100004u, 0xffbf0000u)),
              "ee.Write64(ee.GetGprU32(29) + static_cast<uint32_t>(0), ee.GetGprU64(31));");
    EXPECT_EQ(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x00100020u, 0x42000038u)),
              "ee.SetInterruptsEnabled(true);");
}

TEST(EeRuntimeTest, MemoryGprHiLoFpuLqSqMmiAndSyscalls) {
    ee::EeRuntime ee;
    ee.SetGprU32(8, 10);
    ee.SetGprU32(9, 7);
    EXPECT_EQ(ee.GetGprU32(0), 0u);
    ee.SetGprU32(0, 999);
    EXPECT_EQ(ee.GetGprU32(0), 0u);

    // Scratchpad & Main RAM (including 64-bit SD/LD and 16-bit SH/LH)
    ee.Write32(ee::kScratchpadBase + 16, 0xCAFEBABEu);
    EXPECT_EQ(ee.Read32(ee::kScratchpadBase + 16), 0xCAFEBABEu);
    ee.Write64(0x00100010u, 0x0123456789ABCDEFull);
    EXPECT_EQ(ee.Read64(0x00100010u), 0x0123456789ABCDEFull);
    ee.Write16(0x00100018u, 0xABCDu);
    EXPECT_EQ(ee.Read16(0x00100018u), 0xABCDu);
    ee.Write128(0x00100020u, ee::Reg128{0x1122334455667788ull, 0x99AABBCCDDEEFF00ull});
    const auto q = ee.Read128(0x00100023u);  // unaligned LQ/SQ masks low 4 bits
    EXPECT_EQ(q.lo, 0x1122334455667788ull);
    EXPECT_EQ(q.hi, 0x99AABBCCDDEEFF00ull);

    // SD / LD / DSLL32 / DSRL32 / SLTI / EI / DI / CTC1 / PADDUW
    ee.SetGprU32(29, 0x00100100u);  // $sp
    ee.SetGprU64(31, 0x0000000000201234ull);  // $ra
    EXPECT_TRUE(ee.StepInterpreter(0x00100000u, 0xffbf0000u));  // sd $ra, 0($sp)
    ee.SetGprU64(31, 0);
    EXPECT_TRUE(ee.StepInterpreter(0x00100004u, 0xdfbf0000u));  // ld $ra, 0($sp)
    EXPECT_EQ(ee.GetGprU64(31), 0x0000000000201234ull);

    ee.SetGprU64(4, 0x12345678ull);
    EXPECT_TRUE(ee.StepInterpreter(0x00100008u, 0x0004203cu));  // dsll32 $a0, $a0, 0
    EXPECT_EQ(ee.GetGprU64(4), 0x1234567800000000ull);
    EXPECT_TRUE(ee.StepInterpreter(0x0010000Cu, 0x0004203eu));  // dsrl32 $a0, $a0, 0
    EXPECT_EQ(ee.GetGprU64(4), 0x0000000012345678ull);

    EXPECT_TRUE(ee.StepInterpreter(0x00100010u, 0x42000038u));  // ei
    EXPECT_TRUE(ee.InterruptsEnabled());
    EXPECT_TRUE(ee.StepInterpreter(0x00100014u, 0x42000039u));  // di
    EXPECT_FALSE(ee.InterruptsEnabled());

    ee.SetGprU32(4, 0x00000001u);
    EXPECT_TRUE(ee.StepInterpreter(0x00100018u, 0x28820002u));  // slti $v0, $a0, 2
    EXPECT_EQ(ee.GetGprU32(2), 1u);

    ee.SetGpr128(10, ee::Reg128{0xFFFFFFFFull, 0x10ull});
    ee.SetGpr128(11, ee::Reg128{0x00000005ull, 0x20ull});
    ee.ExecMmiPadduw(12, 10, 11);
    EXPECT_EQ(ee.GetGpr128(12).lo, 0xFFFFFFFFull);  // unsigned saturating add
    EXPECT_EQ(ee.GetGpr128(12).hi, 0x30ull);

    ee.SetGprU32(0, 0);
    EXPECT_TRUE(ee.StepInterpreter(0x0010001Cu, 0x44c0f800u));  // ctc1 $zero, $31
    EXPECT_EQ(ee.GetCop1Ctrl(31), 0u);

    // MULT $t0, $t1 => LO = 70
    const u32 mult_raw = (8u << 21) | (9u << 16) | 0x18u;
    EXPECT_TRUE(ee.StepInterpreter(0x00100020u, mult_raw));
    EXPECT_EQ(ee.GetLo(), 70u);

    // COP1 ADD.S $f3, $f1, $f2
    ee.SetFpr(1, 2.5f);
    ee.SetFpr(2, 1.5f);
    const u32 adds_raw = (0x11u << 26) | (0x10u << 21) | (2u << 16) | (1u << 11) | (3u << 6) | 0x00u;
    EXPECT_TRUE(ee.StepInterpreter(0x00100024u, adds_raw));
    EXPECT_EQ(ee.GetFpr(3), 4.0f);

    // Syscall passes $v1 ID
    u32 seen_syscall = 0;
    ee.SetSyscallHandler([&](ee::EeRuntime&, GuestAddress, u32 id) { seen_syscall = id; });
    ee.SetGprU32(3, 0x76);
    ee.HandleSyscall(0x00100028u);
    EXPECT_EQ(seen_syscall, 0x76u);

    // Unsupported traps explicitly
    EXPECT_FALSE(ee.StepInterpreter(0x0010002Cu, 0xF0000000u));
    EXPECT_EQ(ee.UnsupportedTrapCount(), 1u);
}

TEST(CdvdTest, ParsesPs2SystemCnf) {
    const std::string sample =
        "BOOT2 = cdrom0:\\SLUS_203.12;1\r\n"
        "VER = 1.00\r\n"
        "VMODE = NTSC\r\n";
    const auto info = cdvd::Iso9660Extractor::ParseSystemCnf(sample);
    EXPECT_EQ(info.boot2_path, "SLUS_203.12");
    EXPECT_EQ(info.version, "1.00");
    EXPECT_EQ(info.vmode, "NTSC");
}

TEST(HardwareSubsystemsTest, VuDmaSifIopGifGsSpu2AndProfiler) {
    vu::VectorUnit vu0(0, 4096, 4096);
    EXPECT_EQ(vu0.GetVf(0).w, 1.0f);
    vu0.SetVf(1, {1.0f, 2.0f, 3.0f, 4.0f});
    vu0.SetVf(2, {5.0f, 6.0f, 7.0f, 8.0f});
    vu0.VAdd(3, 1, 2);
    EXPECT_EQ(vu0.GetVf(3).x, 6.0f);
    EXPECT_EQ(vu0.GetVf(3).w, 12.0f);

    dma::DmaController dmac;
    u32 seen_qwc = 0;
    dmac.SetCallback(dma::DmaChannelId::Gif, [&](dma::DmaChannelId, GuestAddress, u32 qwc) {
        seen_qwc = qwc;
    });
    EXPECT_TRUE(dmac.TriggerNormalTransfer(dma::DmaChannelId::Gif, 0x00200000u, 8));
    EXPECT_EQ(seen_qwc, 8u);

    sif::SifInterface sif_bus;
    sif_bus.RegisterRpcServer(0x80000001u, [](const sif::SifRpcPacket&) { return true; });
    EXPECT_TRUE(sif_bus.CallRpc({0x80000001u, 1, 0, 0, 0, 0}));

    iop::IopRuntime iop;
    EXPECT_EQ(iop.RamSize(), iop::kIopRamSize);

    const auto tag = gif::GifTag::Decode((1ull << 15) | 4ull, 0x051u);
    EXPECT_EQ(tag.nloop, 4u);
    EXPECT_TRUE(tag.eop);
    EXPECT_EQ(tag.EffectiveNreg(), 16u);
    gs::GsState gs_state;
    gs_state.WriteReg(static_cast<u8>(gs::GsReg::Xyz2), 0x100u);
    EXPECT_EQ(gs_state.primitive_submissions, 1u);

    spu2::Spu2State spu;
    spu.KeyOn(0, 3);
    EXPECT_TRUE(spu.cores[0][3].key_on);

    profiler::FrameMetricsTracker tracker;
    for (int i = 0; i < 100; ++i) tracker.RecordFrameMs(16.666);
    const auto snap = tracker.Compute(32u * 1024u * 1024u, 0, false);
    EXPECT_GT(snap.average_fps, 59.0);
    EXPECT_GT(snap.one_percent_low_fps, 59.0);
}

TEST(R5900DecoderTest, CoversAdditionalMmiGroupsFromUpstreamTables) {
    const auto make_mmi = [](u32 group, u32 sub) {
        return (0x1Cu << 26) | (1u << 21) | (2u << 16) | (3u << 11) |
               ((sub & 0x1Fu) << 6) | (group & 0x3Fu);
    };
    struct Case { u32 group; u32 sub; mips::Opcode opcode; const char* mnemonic; };
    const Case cases[] = {
        {0x08, 0x1E, mips::Opcode::Pext5, "pext5"},
        {0x08, 0x1F, mips::Opcode::Ppac5, "ppac5"},
        {0x28, 0x01, mips::Opcode::Pabsw, "pabsw"},
        {0x28, 0x04, mips::Opcode::Padsbh, "padsbh"},
        {0x09, 0x00, mips::Opcode::Pmaddw, "pmaddw"},
        {0x09, 0x1A, mips::Opcode::Pexeh, "pexeh"},
        {0x29, 0x00, mips::Opcode::Pmadduw, "pmadduw"},
        {0x29, 0x1E, mips::Opcode::Pexcw, "pexcw"},
    };
    for (const auto& item : cases) {
        const auto decoded = mips::R5900Decoder::Decode(0x00100000u, make_mmi(item.group, item.sub));
        ASSERT_TRUE(decoded.is_supported) << item.mnemonic;
        EXPECT_EQ(decoded.opcode, item.opcode) << item.mnemonic;
        EXPECT_EQ(mips::R5900Decoder::Disassemble(decoded).substr(0, std::char_traits<char>::length(item.mnemonic)), item.mnemonic);
    }
    const auto invalid = mips::R5900Decoder::Decode(0x00100000u, make_mmi(0x08, 0x0C));
    EXPECT_FALSE(invalid.is_supported);
}
