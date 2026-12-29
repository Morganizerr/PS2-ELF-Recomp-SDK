#include <gtest/gtest.h>

#include "ps2sdk/dma/dma_controller.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/game_profile.hpp"
#include "ps2sdk/gif/gif_packet.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "ps2sdk/vulkan/vk_backend.hpp"
#include "synthetic_elf_builder.hpp"

#include <cmath>
#include <vector>

using namespace ps2sdk;

namespace {

// Encoding helpers for clean-room R5900 differential test programs
constexpr u32 EncR(u8 rs, u8 rt, u8 rd, u8 sa, u8 funct) noexcept {
    return (static_cast<u32>(rs) << 21) | (static_cast<u32>(rt) << 16) |
           (static_cast<u32>(rd) << 11) | (static_cast<u32>(sa) << 6) | funct;
}
constexpr u32 EncI(u8 op, u8 rs, u8 rt, i16 imm) noexcept {
    return (static_cast<u32>(op) << 26) | (static_cast<u32>(rs) << 21) |
           (static_cast<u32>(rt) << 16) | static_cast<u16>(imm);
}
constexpr u32 EncJ(u8 op, u32 target) noexcept {
    return (static_cast<u32>(op) << 26) | ((target >> 2) & 0x03FFFFFFu);
}

void ExpectEeStatesEqual(const ee::EeRuntime& interp, const ee::EeRuntime& native) {
    for (u8 r = 0; r < 32; ++r) {
        const auto a = interp.GetGpr128(r);
        const auto b = native.GetGpr128(r);
        EXPECT_EQ(a.lo, b.lo) << "GPR lo mismatch at $" << int(r);
        EXPECT_EQ(a.hi, b.hi) << "GPR hi mismatch at $" << int(r);
    }
    EXPECT_EQ(interp.GetHi(), native.GetHi());
    EXPECT_EQ(interp.GetLo(), native.GetLo());
    EXPECT_EQ(interp.GetHi1(), native.GetHi1());
    EXPECT_EQ(interp.GetLo1(), native.GetLo1());
    EXPECT_EQ(interp.InterruptsEnabled(), native.InterruptsEnabled());
}

}  // namespace

TEST(DifferentialTest, ArithmeticLogicalAndShiftsMatch) {
    const std::vector<u32> prog = {
        EncI(0x09, 0, 8, -10),           // addiu $t0, $zero, -10 (sign extended to 64-bit)
        EncI(0x09, 0, 9, 7),             // addiu $t1, $zero, 7
        EncR(8, 9, 10, 0, 0x21),         // addu  $t2, $t0, $t1  => -3
        EncR(8, 9, 11, 0, 0x23),         // subu  $t3, $t0, $t1  => -17
        EncR(8, 9, 12, 0, 0x24),         // and   $t4, $t0, $t1
        EncR(8, 9, 13, 0, 0x25),         // or    $t5, $t0, $t1
        EncR(8, 9, 14, 0, 0x26),         // xor   $t6, $t0, $t1
        EncR(8, 9, 15, 0, 0x27),         // nor   $t7, $t0, $t1
        EncR(0, 9, 16, 4, 0x00),         // sll   $s0, $t1, 4    => 112
        EncR(9, 16, 17, 0, 0x06),        // srlv  $s1, $s0, $t1
        EncR(8, 9, 0, 0, 0x18),          // mult  $t0, $t1       => -70
        EncR(0, 0, 18, 0, 0x12),         // mflo  $s2
        EncR(0, 0, 19, 0, 0x10),         // mfhi  $s3
        EncR(8, 9, 0, 0, 0x1A),          // div   $t0, $t1       => q=-1, r=-3
        EncR(0, 0, 20, 0, 0x12),         // mflo  $s4
        EncR(0, 0, 21, 0, 0x10),         // mfhi  $s5
        EncR(31, 0, 0, 0, 0x08),         // jr    $ra
        0x00000000u,                     // nop
    };

    ee::EeRuntime interp;
    const GuestAddress base = 0x00100000u;
    for (std::size_t i = 0; i < prog.size(); ++i) {
        interp.Write32(base + static_cast<u32>(i * 4), prog[i]);
    }
    interp.SetGprU32(31, 0xFFFFFFFCu);
    interp.RunInterpreter(base, 100, 0xFFFFFFFCu);

    ee::EeRuntime native;
    native.SetGprU32(31, 0xFFFFFFFCu);
    native.SetGprU32(8, static_cast<u32>(-10));
    native.SetGprU32(9, 7);
    native.SetGprU32(10, native.GetGprU32(8) + native.GetGprU32(9));
    native.SetGprU32(11, native.GetGprU32(8) - native.GetGprU32(9));
    native.SetGprU64(12, native.GetGprU64(8) & native.GetGprU64(9));
    native.SetGprU64(13, native.GetGprU64(8) | native.GetGprU64(9));
    native.SetGprU64(14, native.GetGprU64(8) ^ native.GetGprU64(9));
    native.SetGprU64(15, ~(native.GetGprU64(8) | native.GetGprU64(9)));
    native.SetGprU32(16, native.GetGprU32(9) << 4);
    native.SetGprU32(17, native.GetGprU32(16) >> (native.GetGprU32(9) & 0x1Fu));
    native.ExecMult(8, 9);
    native.SetGprU64(18, native.GetLo());
    native.SetGprU64(19, native.GetHi());
    native.ExecDiv(8, 9);
    native.SetGprU64(20, native.GetLo());
    native.SetGprU64(21, native.GetHi());

    ExpectEeStatesEqual(interp, native);
    EXPECT_EQ(interp.GetGprI32(10), -3);
    EXPECT_EQ(interp.GetGprI32(18), -70);
    EXPECT_EQ(interp.GetGprI32(20), -1);
    EXPECT_EQ(interp.GetGprI32(21), -3);
}

TEST(DifferentialTest, BranchDelaySlotEvaluatesConditionBeforeSlot) {
    // Crucial MIPS test: beq $t0, $t1, target where delay slot modifies $t0!
    // Initially $t0 == $t1 == 5 -> branch MUST BE TAKEN even though delay slot sets $t0 = 99.
    const std::vector<u32> prog = {
        EncI(0x09, 0, 8, 5),       // 0x00: addiu $t0, $zero, 5
        EncI(0x09, 0, 9, 5),       // 0x04: addiu $t1, $zero, 5
        EncI(0x04, 8, 9, 2),       // 0x08: beq   $t0, $t1, +2 (to 0x14)
        EncI(0x09, 0, 8, 99),      // 0x0C: addiu $t0, $zero, 99  (delay slot!)
        EncI(0x09, 0, 10, 111),    // 0x10: addiu $t2, $zero, 111 (SKIPPED if branch taken)
        EncI(0x09, 0, 11, 222),    // 0x14: addiu $t3, $zero, 222 (target)
        EncR(31, 0, 0, 0, 0x08),   // 0x18: jr    $ra
        0x00000000u,               // 0x1C: nop
    };

    ee::EeRuntime interp;
    const GuestAddress base = 0x00100000u;
    for (std::size_t i = 0; i < prog.size(); ++i) {
        interp.Write32(base + static_cast<u32>(i * 4), prog[i]);
    }
    interp.SetGprU32(31, 0xFFFFFFFCu);
    interp.RunInterpreter(base, 50, 0xFFFFFFFCu);

    EXPECT_EQ(interp.GetGprU32(8), 99u);    // delay slot executed
    EXPECT_EQ(interp.GetGprU32(10), 0u);    // fallthrough skipped
    EXPECT_EQ(interp.GetGprU32(11), 222u);  // target executed

    // Verify StaticRecompiler emits condition capture BEFORE delay slot!
    std::vector<u8> elf_bytes = test::BuildValidSyntheticPs2Elf();
    const auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, "synthetic.elf");
    ASSERT_TRUE(analysis.Ok());
    const auto recomp = recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
    ASSERT_TRUE(recomp.Ok());
    EXPECT_NE(recomp.Value().cpp_source.find("const bool _br_take ="), std::string::npos);
    EXPECT_NE(recomp.Value().cpp_source.find("Static Recompiler v0.5.1"), std::string::npos);
}

TEST(DifferentialTest, BranchLikelyNullifiesDelaySlotWhenNotTaken) {
    const std::vector<u32> prog = {
        EncI(0x09, 0, 8, 1),       // 0x00: addiu $t0, $zero, 1
        EncI(0x09, 0, 9, 2),       // 0x04: addiu $t1, $zero, 2
        EncI(0x14, 8, 9, 2),       // 0x08: beql  $t0, $t1, +2 (NOT taken)
        EncI(0x09, 0, 10, 777),    // 0x0C: addiu $t2, $zero, 777 (MUST BE NULLIFIED)
        EncI(0x09, 0, 11, 888),    // 0x10: addiu $t3, $zero, 888 (executed)
        EncR(31, 0, 0, 0, 0x08),   // 0x14: jr    $ra
        0x00000000u,               // 0x18: nop
    };

    ee::EeRuntime interp;
    const GuestAddress base = 0x00100000u;
    for (std::size_t i = 0; i < prog.size(); ++i) {
        interp.Write32(base + static_cast<u32>(i * 4), prog[i]);
    }
    interp.SetGprU32(31, 0xFFFFFFFCu);
    interp.RunInterpreter(base, 50, 0xFFFFFFFCu);

    EXPECT_EQ(interp.GetGprU32(10), 0u);
    EXPECT_EQ(interp.GetGprU32(11), 888u);
}

TEST(DifferentialTest, MemoryMmiAndFunctionCallsMatch) {
    const GuestAddress base = 0x00100000u;
    const std::vector<u32> prog = {
        EncI(0x09, 0, 29, 0x2000),  // 0x00: addiu $sp, $zero, 0x2000
        EncI(0x09, 0, 4, 15),       // 0x04: addiu $a0, $zero, 15
        EncJ(0x03, base + 0x18),    // 0x08: jal   callee
        EncI(0x09, 0, 5, 27),       // 0x0C: addiu $a1, $zero, 27 (delay slot!)
        EncI(0x2B, 29, 2, 0),       // 0x10: sw    $v0, 0($sp)
        EncR(31, 0, 0, 0, 0x08),    // 0x14: jr    $ra (wait, overwritten by jal -> use sentinel in $s0)
        // callee (0x18):
        EncR(4, 5, 2, 0, 0x21),     // 0x18: addu  $v0, $a0, $a1  => 42
        EncR(31, 0, 0, 0, 0x08),    // 0x1C: jr    $ra
        0x00000000u,                // 0x20: nop
    };

    ee::EeRuntime interp;
    for (std::size_t i = 0; i < prog.size(); ++i) {
        interp.Write32(base + static_cast<u32>(i * 4), prog[i]);
    }
    // Use $ra=0xFFFFFFFC when stopping; set up call frame cleanly by halting at 0x14
    interp.SetTraceEnabled(true, 64);
    interp.RunInterpreter(base, 50, base + 0x14);

    EXPECT_EQ(interp.GetGprU32(2), 42u);
    EXPECT_EQ(interp.Read32(0x2000u), 42u);
    EXPECT_FALSE(interp.GetTrace().empty());

    // MMI differential checks
    interp.SetGpr128(10, ee::Reg128{0x0000000300000001ull, 0x0000000700000005ull});
    interp.SetGpr128(11, ee::Reg128{0x0000000400000002ull, 0x0000000800000006ull});
    interp.ExecMmiPmaxw(12, 10, 11);
    EXPECT_EQ(interp.GetGpr128(12).lo, 0x0000000400000002ull);
    interp.ExecMmiPminw(13, 10, 11);
    EXPECT_EQ(interp.GetGpr128(13).lo, 0x0000000300000001ull);
    interp.ExecMmiPcpyld(14, 10, 11);
    EXPECT_EQ(interp.GetGpr128(14).lo, interp.GetGpr128(11).lo);
    EXPECT_EQ(interp.GetGpr128(14).hi, interp.GetGpr128(10).lo);
}

TEST(SubsystemV051Test, DmaChainGifGsVulkanIopSpu2AndGameToml) {
    // 1. DMA chain mode (CNT -> END)
    ee::EeRuntime ee;
    const u64 tag_cnt = 2ull | (1ull << 28);   // qwc=2, id=CNT
    const u64 tag_end = 1ull | (7ull << 28);   // qwc=1, id=END
    ee.Write64(0x00100000u, tag_cnt);
    ee.Write64(0x00100030u, tag_end);

    dma::DmaController dmac;
    u32 total_qwc = 0;
    dmac.SetCallback(dma::DmaChannelId::Gif, [&](dma::DmaChannelId, GuestAddress, u32 qwc) {
        total_qwc += qwc;
    });
    EXPECT_TRUE(dmac.TriggerChainTransfer(
        dma::DmaChannelId::Gif, 0x00100000u, [&](GuestAddress addr) { return ee.Read64(addr); }));
    EXPECT_EQ(total_qwc, 3u);
    EXPECT_EQ(dmac.Channel(dma::DmaChannelId::Gif).quadwords_transferred, 3u);

    // 2. GIF PACKED A+D stream -> GS framebuffer + GsVulkanBackend staging
    gs::GsState gs;
    vulkan::GsVulkanBackend vk(gs);
    EXPECT_TRUE(vk.Initialize({}));
    gs.ConfigureFramebuffer(64, 64);
    gs.ClearFramebuffer(0xFF000000u);

    // GIF tag: NLOOP=3, EOP=1, PRE=1, PRIM=6 (Sprite), FLG=PACKED, NREG=1, REGS=0xE (A+D)
    const u64 gif_lo = 3ull | (1ull << 15) | (1ull << 46) | (6ull << 47) | (1ull << 60);
    const u64 gif_hi = 0x0Eull;
    const u64 xyz0 = (10ull << 4) | ((10ull << 4) << 16);
    const u64 xyz1 = (20ull << 4) | ((20ull << 4) << 16);
    const std::vector<u64> stream = {
        gif_lo, gif_hi,
        0xFF112233ull, static_cast<u64>(gs::GsReg::Rgbaq),
        xyz0, static_cast<u64>(gs::GsReg::Xyz2),
        xyz1, static_cast<u64>(gs::GsReg::Xyz2),
    };
    const auto gstats = gif::GifPacketDecoder::DecodeStream(
        stream, [&](u8 reg, u64 val) { gs.WriteReg(reg, val); });
    EXPECT_EQ(gstats.tags_decoded, 1u);
    EXPECT_EQ(gs.draw_calls, 1u);
    EXPECT_EQ(gs.ReadPixel(15, 15), 0xFF112233u);
    vk.SubmitFrame();
    EXPECT_EQ(vk.FramesSubmitted(), 1u);
    EXPECT_EQ(vk.StagingBuffer()[15 * 64 + 15], 0xFF112233u);

    // 3. IOP RAM & module lookup
    iop::IopRuntime iop;
    iop.Write32(0x100u, 0x12345678u);
    EXPECT_EQ(iop.Read32(0x100u), 0x12345678u);
    iop.RegisterModule({"sio2man", 0x10000u, 4096u, true});
    ASSERT_NE(iop.FindModule("sio2man"), nullptr);

    // 4. SPU2 RAM & mixing
    spu2::Spu2State spu;
    spu.KeyOn(0, 5);
    EXPECT_EQ(spu.ActiveVoiceCount(), 1u);
    EXPECT_TRUE(spu.WriteRam16(0x20u, 0xBEEFu));
    EXPECT_EQ(spu.ReadRam16(0x20u), 0xBEEFu);
    std::vector<i16> pcm(64, 1);
    EXPECT_EQ(spu.MixSamples(pcm), 32u);
    EXPECT_EQ(pcm[0], 0);

    // 5. GameProfile TOML round-trip
    GameProfile p;
    p.game_id = "TEST-12345";
    p.title = "Homebrew Sample";
    p.entry_point = 0x00100000u;
    p.compatibility_flags = {"strict_fp", "no_fastmem"};
    const auto parsed = GameProfile::ParseToml(p.ToToml());
    ASSERT_TRUE(parsed.Ok());
    EXPECT_EQ(parsed.Value().game_id, "TEST-12345");
    EXPECT_EQ(parsed.Value().entry_point, 0x00100000u);
    EXPECT_EQ(parsed.Value().compatibility_flags.size(), 2u);
}

TEST(DiagnosticsTest, UnsupportedInstructionsReportCategoryOpcodeAndAddress) {
    // COP2/VU0 LQC2 (primary opcode 0x36)
    const u32 lqc2_raw = (0x36u << 26) | (4u << 21) | (1u << 16);
    const auto d = mips::R5900Decoder::Decode(0x00100400u, lqc2_raw);
    EXPECT_FALSE(d.is_supported);
    EXPECT_EQ(d.category, mips::InstructionCategory::Cop2);
    EXPECT_EQ(d.primary_opcode, 0x36u);

    ee::EeRuntime ee;
    EXPECT_FALSE(ee.StepInterpreter(0x00100400u, lqc2_raw));
    EXPECT_EQ(ee.UnsupportedTrapCount(), 1u);
    const std::string diag = ee.LastUnsupportedDiagnostic();
    EXPECT_NE(diag.find("0x00100400"), std::string::npos);
    EXPECT_NE(diag.find("COP2"), std::string::npos);
    EXPECT_NE(diag.find("0x36"), std::string::npos);
}
