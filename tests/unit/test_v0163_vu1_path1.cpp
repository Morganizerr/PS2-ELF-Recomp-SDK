#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"

#include <gtest/gtest.h>
#include <cstring>
#include <vector>

using namespace ps2sdk;

namespace {
u64 PackGifTagLo(u16 nloop, bool eop, bool pre, u16 prim, gif::GifMode flg, u8 nreg) {
    return static_cast<u64>(nloop & 0x7FFFu) |
           (eop ? (1ull << 15) : 0ull) |
           (pre ? (1ull << 46) : 0ull) |
           (static_cast<u64>(prim & 0x7FFu) << 47) |
           (static_cast<u64>(static_cast<u8>(flg) & 0x3u) << 58) |
           (static_cast<u64>(nreg & 0xFu) << 60);
}
u64 PackXyz(u16 x, u16 y, u32 z) {
    return static_cast<u64>(x << 4) |
           (static_cast<u64>(y << 4) << 16) |
           (static_cast<u64>(z) << 32);
}
}

TEST(Vu1GraphicsIntegration, XgkickDataMemoryIsForwardedThroughGifIntoGs) {
    ee::EeRuntime ee;
    gs::GraphicsBridge bridge;
    bridge.Init(64, 64,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });

    // One GIF PACKED tag plus three A+D writes: RGBAQ and two XYZ2 vertices.
    std::vector<u8> packet(64, 0);
    const u64 words[8] = {
        PackGifTagLo(3, true, true, 6, gif::GifMode::Packed, 1), 0x0Eull,
        0xFF3366CCull, static_cast<u64>(gs::GsReg::Rgbaq),
        PackXyz(8, 9, 100), static_cast<u64>(gs::GsReg::Xyz2),
        PackXyz(19, 20, 100), static_cast<u64>(gs::GsReg::Xyz2),
    };
    std::memcpy(packet.data(), words, sizeof(words));

    ASSERT_TRUE(bridge.Vu1().UploadData(0, packet));
    ASSERT_TRUE(bridge.Vu1().TriggerXgkick(0, 4));

    EXPECT_EQ(bridge.Stats().path1_xgkick_packets, 1u);
    EXPECT_EQ(bridge.Stats().gif_tags_decoded, 1u);
    EXPECT_EQ(bridge.Stats().gif_reg_writes, 4u);
    EXPECT_EQ(bridge.Gs().ReadPixel(12, 14), 0xFF3366CCu);
    EXPECT_GT(bridge.Gs().draw_calls, 0u);
}

TEST(Vu1GraphicsIntegration, Vif1MpgMscalExecutesUploadedMicroprogram) {
    ee::EeRuntime ee;
    gs::GraphicsBridge bridge;
    bridge.Init(64, 64,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });

    bridge.Vu1().Core().SetVf(1, {1.f, 2.f, 3.f, 4.f});
    bridge.Vu1().Core().SetVf(2, {10.f, 20.f, 30.f, 40.f});

    const GuestAddress madr = 0x30000u;
    ee.Write32(madr + 0, (0x4Au << 24) | (1u << 16)); // MPG: one pair
    ee.Write32(madr + 4, 0x8000033Cu);                 // lower: NOP + E bit
    ee.Write32(madr + 8, (1u << 30) | (0xFu << 21) | (2u << 16) |
                              (1u << 11) | (3u << 6) | 0x28u); // VADD vf3,vf1,vf2
    ee.Write32(madr + 12, (0x14u << 24));              // MSCAL 0

    ASSERT_TRUE(bridge.SubmitDmaVif1Normal(madr, 1));
    EXPECT_EQ(bridge.Stats().vu1_mpg_uploads, 1u);
    EXPECT_EQ(bridge.Stats().vu1_mscal_runs, 1u);
    const auto vf3 = bridge.Vu1().Core().GetVf(3);
    EXPECT_FLOAT_EQ(vf3.x, 11.f);
    EXPECT_FLOAT_EQ(vf3.y, 22.f);
    EXPECT_FLOAT_EQ(vf3.z, 33.f);
    EXPECT_FLOAT_EQ(vf3.w, 44.f);
}
