#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/dma/dma_controller.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gif/gif_packet.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/ir/ir.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/project/project_generator.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/vif/vif_packet.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "ps2sdk/vulkan/vk_backend.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <filesystem>
#include <unordered_map>
#include <vector>

using namespace ps2sdk;

TEST(AnalysisV060Test, DiscoversFunctionsXrefsAndRecursion) {
    // 0x00100000: func_main -> jal 0x00100010; nop; jr $ra; nop
    // 0x00100010: func_rec  -> jal 0x00100010; nop; jr $ra; nop
    std::vector<mips::DecodedInstruction> insns = {
        mips::R5900Decoder::Decode(0x00100000u, 0x0C040004u),  // jal 0x00100010
        mips::R5900Decoder::Decode(0x00100004u, 0x00000000u),  // nop
        mips::R5900Decoder::Decode(0x00100008u, 0x03E00008u),  // jr $ra
        mips::R5900Decoder::Decode(0x0010000Cu, 0x00000000u),  // nop
        mips::R5900Decoder::Decode(0x00100010u, 0x0C040004u),  // jal 0x00100010 (self-recursive)
        mips::R5900Decoder::Decode(0x00100014u, 0x00000000u),  // nop
        mips::R5900Decoder::Decode(0x00100018u, 0x03E00008u),  // jr $ra
        mips::R5900Decoder::Decode(0x0010001Cu, 0x00000000u),  // nop
    };
    std::unordered_map<GuestAddress, std::string> syms = {
        {0x00100000u, "main"},
        {0x00100010u, "rec"},
    };

    const auto db = analysis::FunctionAnalyzer::Analyze(0x00100000u, insns, syms);
    EXPECT_EQ(db.functions.size(), 2u);
    EXPECT_EQ(db.direct_calls, 2u);
    EXPECT_EQ(db.returns, 2u);
    EXPECT_EQ(db.recursive_functions, 1u);

    const auto* main_fn = db.FindFunction(0x00100000u);
    ASSERT_NE(main_fn, nullptr);
    EXPECT_EQ(main_fn->name, "main");
    EXPECT_TRUE(main_fn->from_symbol);
    EXPECT_FALSE(main_fn->is_recursive);

    const auto* rec_fn = db.FindFunction(0x00100014u);
    ASSERT_NE(rec_fn, nullptr);
    EXPECT_EQ(rec_fn->name, "rec");
    EXPECT_TRUE(rec_fn->is_recursive);
}

TEST(IrOptimizerV060Test, DeadCodeAndConstantFoldingWorkSafely) {
    // lui $t0, 0x0010; ori $t0, $t0, 0x0024; addu $t1, $t0, $zero; addu $zero, $t0, $t1; nop
    std::vector<mips::DecodedInstruction> insns = {
        mips::R5900Decoder::Decode(0x00100000u, 0x3C080010u),  // lui  $t0, 0x0010
        mips::R5900Decoder::Decode(0x00100004u, 0x35080024u),  // ori  $t0, $t0, 0x0024
        mips::R5900Decoder::Decode(0x00100008u, 0x01004821u),  // addu $t1, $t0, $zero
        mips::R5900Decoder::Decode(0x0010000Cu, 0x01090021u),  // addu $zero, $t0, $t1
        mips::R5900Decoder::Decode(0x00100010u, 0x00000000u),  // nop
    };
    const auto cfg = analysis::CfgBuilder::Build(0x00100000u, insns);
    auto mod = ir::IrBuilder::Build("test_mod", cfg);
    const auto stats = ir::IrBuilder::Optimize(mod, ir::OptLevel::O2);

    EXPECT_EQ(stats.dead_zero_writes_removed, 1u);
    EXPECT_EQ(stats.nops_removed, 1u);
    EXPECT_EQ(stats.constants_folded, 3u);
    ASSERT_FALSE(mod.functions.empty());
    const auto& bb = mod.functions[0].blocks[0];
    EXPECT_TRUE(bb.instrs[1].has_folded_const);
    EXPECT_EQ(bb.instrs[1].folded_u32, 0x00100024u);
    EXPECT_TRUE(bb.instrs[3].dead);
    EXPECT_TRUE(bb.instrs[4].dead);
}

TEST(EeRuntimeV060Test, SaveAndLoadStateRoundTrip) {
    ee::EeRuntime ee1(64 * 1024);
    ee1.SetGprU64(8, 0x1122334455667788ull);
    ee1.SetHi(0xDEADBEEFull);
    ee1.SetLo(0xCAFEBABEull);
    ee1.SetPc(0x00100020u);
    ee1.SetCop0(ee::kCop0Status, 0x20000001u);
    ee1.SetFpr(4, 3.25f);
    ee1.Write32(0x100u, 0xA5A55A5Au);

    const auto snap = ee1.SaveState(true);

    ee::EeRuntime ee2(64 * 1024);
    ASSERT_TRUE(ee2.LoadState(snap));
    EXPECT_EQ(ee2.GetGprU64(8), 0x1122334455667788ull);
    EXPECT_EQ(ee2.GetHi(), 0xDEADBEEFull);
    EXPECT_EQ(ee2.GetLo(), 0xCAFEBABEull);
    EXPECT_EQ(ee2.GetPc(), 0x00100020u);
    EXPECT_EQ(ee2.GetCop0(ee::kCop0Status), 0x20000001u);
    EXPECT_FLOAT_EQ(ee2.GetFpr(4), 3.25f);
    EXPECT_EQ(ee2.Read32(0x100u), 0xA5A55A5Au);
}

TEST(VuV060Test, MathFlagsAndMicroExecution) {
    vu::VectorUnit vu0(0, 4096, 4096);
    vu0.SetVf(1, {-3.0f, 4.0f, -9.0f, 16.0f});
    vu0.SetVf(2, {2.0f, 1.0f, 5.0f, 4.0f});

    vu0.VAbs(3, 1);
    EXPECT_FLOAT_EQ(vu0.GetVf(3).x, 3.0f);
    EXPECT_FLOAT_EQ(vu0.GetVf(3).z, 9.0f);

    vu0.VMin(4, 1, 2);
    EXPECT_FLOAT_EQ(vu0.GetVf(4).x, -3.0f);
    EXPECT_FLOAT_EQ(vu0.GetVf(4).y, 1.0f);

    vu0.VMax(5, 1, 2);
    EXPECT_FLOAT_EQ(vu0.GetVf(5).z, 5.0f);
    EXPECT_FLOAT_EQ(vu0.GetVf(5).w, 16.0f);

    vu0.VSqrt(1, 3);  // sqrt(16.0f) == 4.0f
    EXPECT_FLOAT_EQ(vu0.GetQ(), 4.0f);

    vu0.VDiv(2, 0, 1, 1);  // 2.0f / 4.0f == 0.5f
    EXPECT_FLOAT_EQ(vu0.GetQ(), 0.5f);

    vu0.VClipW(1, 2);  // |w|=4: z=-9 < -4 sets clip bit 0x20
    EXPECT_NE(vu0.GetClipFlags() & 0x20u, 0u);

    // Microprogram: 1x upper VADD vf6, vf1, vf2 (xyzw mask=0xF) with E-bit set (bit 30)
    const u32 lower_nop = 0x8000033Cu;
    const u32 upper_vadd_e = (1u << 30) | (0xFu << 21) | (2u << 16) | (1u << 11) | (6u << 6) | 0x28u;
    std::array<u8, 8> code{};
    std::memcpy(code.data(), &lower_nop, 4);
    std::memcpy(code.data() + 4, &upper_vadd_e, 4);
    ASSERT_TRUE(vu0.LoadMicroprogram(0, code));
    EXPECT_EQ(vu0.RunMicroProgram(0, 16), 1u);
    EXPECT_FLOAT_EQ(vu0.GetVf(6).x, -1.0f);
    EXPECT_FLOAT_EQ(vu0.GetVf(6).y, 5.0f);
}

TEST(IopV060Test, ExecutesR3000aSubsetAndIrqState) {
    iop::IopRuntime iop;
    iop.Write32(0x100u, 0x24080010u);  // addiu $t0, $zero, 16
    iop.Write32(0x104u, 0x25090004u);  // addiu $t1, $t0, 4
    iop.Write32(0x108u, 0xAD090000u);  // sw    $t1, 0($t0)
    iop.Write32(0x10Cu, 0x8D0A0000u);  // lw    $t2, 0($t0)
    iop.SetPc(0x100u);

    EXPECT_EQ(iop.RunSteps(4), 4u);
    EXPECT_EQ(iop.GetGpr(8), 16u);
    EXPECT_EQ(iop.GetGpr(9), 20u);
    EXPECT_EQ(iop.GetGpr(10), 20u);
    EXPECT_EQ(iop.Timers().counter0, 4u);

    iop.SetIrqMask(0x01u);
    EXPECT_FALSE(iop.HasPendingIrq());
    iop.RaiseIrq(0x01u);
    EXPECT_TRUE(iop.HasPendingIrq());
    iop.AckIrq(0x01u);
    EXPECT_FALSE(iop.HasPendingIrq());
}

TEST(VifDmaSifGifV060Test, DecodesVifAndDispatchesDmaSif) {
    vif::VifState vs;
    bool mpg_hit = false;
    bool mscal_hit = false;
    const std::array<u32, 6> words = {
        0x01000204u,  // STCYCL wl=2, cl=4
        0x07001234u,  // MARK 0x1234
        0x4A010000u,  // MPG num=1 (2 words), imm=0
        0x8000033Cu,
        0x40000028u,
        0x14000000u,  // MSCAL 0
    };
    vif::VifPacketDecoder::DecodeWords(
        words, vs,
        [&](u32 off, std::span<const u32> code) {
            mpg_hit = (off == 0 && code.size() == 2);
        },
        [&](u32 start) {
            mscal_hit = (start == 0);
        });
    EXPECT_EQ(vs.cycle_cl, 4u);
    EXPECT_EQ(vs.cycle_wl, 2u);
    EXPECT_EQ(vs.mark, 0x1234u);
    EXPECT_TRUE(mpg_hit);
    EXPECT_TRUE(mscal_hit);

    dma::DmaController dmac;
    u32 seen_qwc = 0;
    dmac.SetCallback(dma::DmaChannelId::Gif, [&](dma::DmaChannelId, GuestAddress, u32 qwc) {
        seen_qwc += qwc;
    });
    ASSERT_TRUE(dmac.TriggerNormalTransfer(dma::DmaChannelId::Gif, 0x1000u, 8u));
    EXPECT_EQ(seen_qwc, 8u);

    sif::SifInterface sif;
    sif.RegisterRpcServer(0x80000001u, [](const sif::SifRpcPacket& p) { return p.rpc_num == 7; });
    EXPECT_TRUE(sif.CallRpc({0x80000001u, 7, 0, 0, 0, 0}));
    EXPECT_FALSE(sif.CallRpc({0x80000002u, 1, 0, 0, 0, 0}));
    EXPECT_EQ(sif.RpcMisses(), 1u);
}

TEST(GsVulkanV060Test, ScissorDepthBlendAndKnownTestScene) {
    gs::GsState gs;
    gs.ConfigureFramebuffer(64, 64);
    gs.ClearFramebuffer(0xFF000000u, 10u);

    // Enable scissor [10..30, 10..30]
    gs.WriteReg(static_cast<u8>(gs::GsReg::Scissor_1), 10ull | (30ull << 16) | (10ull << 32) | (30ull << 48));
    gs.PlotPixel(5, 5, 0xFFFFFFFFu, 20u);
    EXPECT_EQ(gs.pixels_culled_scissor, 1u);
    EXPECT_EQ(gs.ReadPixel(5, 5), 0xFF000000u);

    // Enable depth test ZTE=1, ZTST=GREATER (3)
    gs.WriteReg(static_cast<u8>(gs::GsReg::Test_1), (1u << 16) | (3u << 17));
    gs.PlotPixel(15, 15, 0xFF00FF00u, 5u);
    EXPECT_EQ(gs.pixels_culled_depth, 1u);
    gs.PlotPixel(15, 15, 0xFF00FF00u, 20u);
    EXPECT_EQ(gs.ReadPixel(15, 15), 0xFF00FF00u);
    EXPECT_EQ(gs.ReadDepth(15, 15), 20u);

    // Known scene via GsVulkanBackend
    gs::GsState scene_gs;
    vulkan::GsVulkanBackend vk(scene_gs);
    ASSERT_TRUE(vk.Initialize({}));
    const auto res = vk.RenderTestScene(160, 120);
    EXPECT_TRUE(res.passed);
    EXPECT_EQ(vk.FramesSubmitted(), 1u);
    EXPECT_GT(res.pixels_drawn, 1000u);
}

TEST(Spu2V060Test, DecodesAdpcmAndMixesNonSilentStereo) {
    spu2::Spu2State spu2;
    std::array<u8, 16> block{};
    block[0] = 0x00;  // filter 0, shift 0
    block[1] = 0x02;  // loop flag
    for (std::size_t i = 2; i < 16; ++i) block[i] = 0x44;  // positive nibbles (+4)

    ASSERT_TRUE(spu2.WriteRamBlock(0, block));
    spu2.cores[0][0].start_addr = 0;
    spu2.cores[0][0].vol_left = 0x3FFF;
    spu2.cores[0][0].vol_right = 0x3FFF;
    spu2.cores[0][0].pitch = 0x1000;
    spu2.KeyOn(0, 0);

    std::array<i16, 64> pcm{};
    EXPECT_EQ(spu2.MixSamples(pcm), 32u);
    EXPECT_GE(spu2.adpcm_blocks_decoded, 1u);

    bool any_nonzero = false;
    for (i16 s : pcm) {
        if (s != 0) any_nonzero = true;
    }
    EXPECT_TRUE(any_nonzero);
}

TEST(ProjectGeneratorV060Test, ScaffoldsGameProjectDirectory) {
    const auto tmp = std::filesystem::temp_directory_path() / "ps2sdk_v060_proj_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);

    GameProfile profile;
    profile.game_id = "TEST_001.00";
    profile.title = "Homebrew Test";
    profile.region = "NTSC-U";

    const auto res = project::ProjectGenerator::Generate(tmp, profile);
    ASSERT_TRUE(res.Ok());
    EXPECT_EQ(res.Value().files_written, 5u);
    EXPECT_TRUE(std::filesystem::exists(tmp / "game.toml"));
    EXPECT_TRUE(std::filesystem::exists(tmp / "CMakeLists.txt"));
    EXPECT_TRUE(std::filesystem::exists(tmp / "src/generated_game.cpp"));
    EXPECT_TRUE(std::filesystem::exists(tmp / "include/game_config.hpp"));
    EXPECT_TRUE(std::filesystem::exists(tmp / "reports/analysis.json"));

    std::filesystem::remove_all(tmp, ec);
}
