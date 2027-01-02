#include "ps2sdk/homelab/homelab_session.hpp"

#include <gtest/gtest.h>

namespace {

TEST(V0181DmacIntc, DmacCompletionRaisesIntcAndCop0ExternalLine) {
    ps2sdk::homelab::HomebrewSession session;
    auto& ee = session.Ee();

    constexpr ps2sdk::u32 kDstat = 0x1000E010u;
    constexpr ps2sdk::u32 kCh1Chcr = 0x10009000u;
    constexpr ps2sdk::u32 kCh1Madr = 0x10009010u;
    constexpr ps2sdk::u32 kCh1Qwc = 0x10009020u;
    constexpr ps2sdk::u32 kIntcStat = 0x1000F000u;
    constexpr ps2sdk::u32 kIntcMask = 0x1000F010u;
    constexpr ps2sdk::u32 kDmacIntcBit = 1u << 7;
    constexpr ps2sdk::u32 kCauseIp2 = 1u << 10;

    ee.Write32(kIntcMask, kDmacIntcBit);
    ee.Write32(kDstat, 1u << 17); // Enable D_STAT channel-1 interrupt mask.
    ee.Write32(kCh1Madr, 0x1000u);
    ee.Write32(kCh1Qwc, 1u);
    ee.Write32(kCh1Chcr, 1u << 8); // Start CH1 normal transfer.

    EXPECT_NE(ee.Read32(kIntcStat) & kDmacIntcBit, 0u);
    EXPECT_NE(ee.GetCop0(13u) & kCauseIp2, 0u);

    ee.Write32(kIntcStat, kDmacIntcBit); // INTC_STAT is write-one-to-clear.
    EXPECT_EQ(ee.Read32(kIntcStat) & kDmacIntcBit, 0u);
    EXPECT_EQ(ee.GetCop0(13u) & kCauseIp2, 0u);
}

TEST(V0181DmacIntc, IntcMaskWriteTogglesBits) {
    ps2sdk::homelab::HomebrewSession session;
    auto& ee = session.Ee();
    constexpr ps2sdk::u32 kIntcMask = 0x1000F010u;
    constexpr ps2sdk::u32 kBit = 1u << 7;

    ee.Write32(kIntcMask, kBit);
    EXPECT_EQ(ee.Read32(kIntcMask) & kBit, kBit);
    ee.Write32(kIntcMask, kBit);
    EXPECT_EQ(ee.Read32(kIntcMask) & kBit, 0u);
}

}  // namespace
