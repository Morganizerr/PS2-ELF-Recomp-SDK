#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/vu1/vu1_runtime.hpp"
#include "ps2sdk/vulkan/vk_backend.hpp"
#include "synthetic_elf_builder.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <vector>

using namespace ps2sdk;

TEST(R5900V061Test, DecodesAndExecutesDaddiuWithSignExtension) {
    // daddiu $t0, $zero, -1  => 0xFFFFFFFFFFFFFFFF
    const u32 raw_neg = (0x19u << 26) | (0u << 21) | (8u << 16) | 0xFFFFu;
    const auto d = mips::R5900Decoder::Decode(0x00100000u, raw_neg);
    EXPECT_TRUE(d.is_supported);
    EXPECT_EQ(d.opcode, mips::Opcode::Daddiu);
    EXPECT_EQ(d.primary_opcode, 0x19u);
    EXPECT_NE(mips::R5900Decoder::Disassemble(d).find("daddiu"), std::string::npos);

    ee::EeRuntime ee;
    ASSERT_TRUE(ee.StepInterpreter(0x00100000u, raw_neg));
    EXPECT_EQ(ee.GetGprU64(8), 0xFFFFFFFFFFFFFFFFull);

    // Verify codegen emits 64-bit sign-extended addition
    const std::string cpp = recompiler::StaticRecompiler::TranslateInstruction(d);
    EXPECT_NE(cpp.find("SetGprU64"), std::string::npos);
}

TEST(R5900V061Test, DecodesAndExecutesUnalignedLdlAndLdr) {
    // Write 0x8877665544332211 at 0x2000 (little-endian doubleword)
    ee::EeRuntime ee;
    ee.Write64(0x2000u, 0x8877665544332211ull);
    ee.SetGprU32(4, 0x2000u);  // $a0 = base

    // ldl $t0, 7($a0) loads full 8 bytes into $t0
    const u32 ldl_raw = (0x1Au << 26) | (4u << 21) | (8u << 16) | 7u;
    const u32 ldr_raw = (0x1Bu << 26) | (4u << 21) | (8u << 16) | 0u;
    const auto dl = mips::R5900Decoder::Decode(0x00100000u, ldl_raw);
    const auto dr = mips::R5900Decoder::Decode(0x00100004u, ldr_raw);
    EXPECT_TRUE(dl.is_supported);
    EXPECT_TRUE(dr.is_supported);
    EXPECT_EQ(dl.opcode, mips::Opcode::Ldl);
    EXPECT_EQ(dr.opcode, mips::Opcode::Ldr);
    EXPECT_NE(mips::R5900Decoder::Disassemble(dl).find("ldl"), std::string::npos);
    EXPECT_NE(mips::R5900Decoder::Disassemble(dr).find("ldr"), std::string::npos);

    ASSERT_TRUE(ee.StepInterpreter(0x00100000u, ldl_raw));
    ASSERT_TRUE(ee.StepInterpreter(0x00100004u, ldr_raw));
    EXPECT_EQ(ee.GetGprU64(8), 0x8877665544332211ull);

    // Partial unaligned test across two doublewords at offset +3
    ee.Write64(0x2008u, 0xFFEEDDCCBBAA9988ull);
    ee.SetGprU64(9, 0ull);
    const u32 ldl_mid = (0x1Au << 26) | (4u << 21) | (9u << 16) | 10u;  // 0x200A
    const u32 ldr_mid = (0x1Bu << 26) | (4u << 21) | (9u << 16) | 3u;   // 0x2003
    ASSERT_TRUE(ee.StepInterpreter(0x00100008u, ldl_mid));
    ASSERT_TRUE(ee.StepInterpreter(0x0010000Cu, ldr_mid));
    EXPECT_EQ(ee.GetGprU64(9), 0xAA99888877665544ull);
}

TEST(Cop2Vu0V061Test, ExecutesCfc2Ctc2Qmfc2Qmtc2Lqc2Sqc2) {
    ee::EeRuntime ee;
    // Verify VF00 hardwired to {0, 0, 0, 1.0f}
    const auto vf0 = ee.GetCop2Vf(0);
    EXPECT_EQ(vf0.lo, 0ull);
    EXPECT_EQ(vf0.hi, 0x3F80000000000000ull);

    // CTC2 / CFC2 with VI register 3
    ee.SetGprU32(8, 0x0000BEEFu);
    const u32 ctc2 = (0x12u << 26) | (0x06u << 21) | (8u << 16) | (3u << 11);
    const u32 cfc2 = (0x12u << 26) | (0x02u << 21) | (9u << 16) | (3u << 11);
    ASSERT_TRUE(ee.StepInterpreter(0x00100000u, ctc2));
    ASSERT_TRUE(ee.StepInterpreter(0x00100004u, cfc2));
    EXPECT_EQ(ee.GetGprU32(9), 0xBEEFu);

    // QMTC2 / QMFC2 with VF register 5
    ee.SetGpr128(10, ee::Reg128{0x1122334455667788ull, 0x99AABBCCDDEEFF00ull});
    const u32 qmtc2 = (0x12u << 26) | (0x05u << 21) | (10u << 16) | (5u << 11);
    const u32 qmfc2 = (0x12u << 26) | (0x01u << 21) | (11u << 16) | (5u << 11);
    ASSERT_TRUE(ee.StepInterpreter(0x00100008u, qmtc2));
    ASSERT_TRUE(ee.StepInterpreter(0x0010000Cu, qmfc2));
    EXPECT_EQ(ee.GetGpr128(11).lo, 0x1122334455667788ull);
    EXPECT_EQ(ee.GetGpr128(11).hi, 0x99AABBCCDDEEFF00ull);

    // LQC2 / SQC2 round-trip through EE RAM
    ee.SetGprU32(4, 0x3000u);
    ee.Write128(0x3000u, ee::Reg128{0xCAFEBABE12345678ull, 0x0102030405060708ull});
    const u32 lqc2 = (0x36u << 26) | (4u << 21) | (7u << 16);
    const u32 sqc2 = (0x3Eu << 26) | (4u << 21) | (7u << 16) | 16u;
    ASSERT_TRUE(ee.StepInterpreter(0x00100010u, lqc2));
    ASSERT_TRUE(ee.StepInterpreter(0x00100014u, sqc2));
    const auto roundtrip = ee.Read128(0x3010u);
    EXPECT_EQ(roundtrip.lo, 0xCAFEBABE12345678ull);
    EXPECT_EQ(roundtrip.hi, 0x0102030405060708ull);
}

TEST(Vu1V061Test, StandaloneVu1ExecutesMscalDma1AndXgkick) {
    vu1::Vu1Runtime vu1;
    EXPECT_EQ(vu1.MicroMemSize(), vu1::kVu1MicroMemBytes);
    EXPECT_EQ(vu1.DataMemSize(), vu1::kVu1DataMemBytes);
    EXPECT_EQ(vu1.Core().Id(), 1u);

    // Upload 1x VADD vf3, vf1, vf2 with E-bit set (bit 30)
    vu1.Core().SetVf(1, {1.0f, 2.0f, 3.0f, 4.0f});
    vu1.Core().SetVf(2, {10.0f, 20.0f, 30.0f, 40.0f});
    const u32 lower_nop = 0x8000033Cu;
    const u32 upper_vadd_e = (1u << 30) | (0xFu << 21) | (2u << 16) | (1u << 11) | (3u << 6) | 0x28u;
    const std::array<u32, 2> code = {lower_nop, upper_vadd_e};
    ASSERT_TRUE(vu1.UploadMicrocode(0, code));

    vu1.SetTops(0x123u);
    vu1.SetItops(0x45u);
    EXPECT_EQ(vu1.ExecuteMscal(0, 16), 1u);
    EXPECT_EQ(vu1.SyncState().top, 0x123u);
    EXPECT_EQ(vu1.SyncState().itop, 0x45u);
    EXPECT_EQ(vu1.SyncState().exec_state, vu1::Vu1ExecState::StoppedByEBit);
    EXPECT_FLOAT_EQ(vu1.Core().GetVf(3).x, 11.0f);
    EXPECT_FLOAT_EQ(vu1.Core().GetVf(3).w, 44.0f);

    // Record DMA1 transfer & trigger XGKICK callback
    std::array<u8, 16> gif_qw{};
    gif_qw[0] = 0xAA;
    gif_qw[15] = 0x55;
    vu1.RecordDma1Transfer(0x100u, gif_qw);
    EXPECT_EQ(vu1.SyncState().dma_transfers, 1u);

    std::size_t kicked_bytes = 0;
    vu1.SetXgkickCallback([&](std::span<const u8> pkt) {
        kicked_bytes = pkt.size();
        EXPECT_EQ(pkt[0], 0xAA);
        EXPECT_EQ(pkt[15], 0x55);
    });
    ASSERT_TRUE(vu1.TriggerXgkick(0x10u, 1u));
    EXPECT_EQ(kicked_bytes, 16u);
    EXPECT_EQ(vu1.SyncState().xgkick_count, 1u);
}

TEST(VulkanHonestyV061Test, StagingBackendDoesNotFakeGpuOrSwapchain) {
    gs::GsState gs;
    vulkan::GsVulkanBackend vk(gs);
    ASSERT_TRUE(vk.Initialize({}));

    const auto caps = vk.QueryCapabilities();
    EXPECT_FALSE(caps.is_gpu_backend);
    EXPECT_FALSE(caps.supports_swapchain);
    EXPECT_EQ(caps.api_version, 0u);

    const auto stage = vk.QueryStageStatus();
    EXPECT_TRUE(stage.software_gs_ready);
    EXPECT_FALSE(stage.vulkan_gpu_rendering_active);
    EXPECT_FALSE(stage.vulkan_swapchain_present_active);

    const auto scene = vk.RenderTestScene(160, 120);
    EXPECT_TRUE(scene.passed);
    EXPECT_FALSE(scene.used_gpu_vulkan);
}
