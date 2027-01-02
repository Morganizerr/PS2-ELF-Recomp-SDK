#include "ps2sdk/homelab/homelab_session.hpp"

#include <gtest/gtest.h>

namespace {

TEST(V0184SchedulerInterrupt, HomebrewSessionPollsAndExecutesExceptionVector) {
    ps2sdk::homelab::HomebrewSession session;
    const auto elf = ps2sdk::homelab::HomebrewSession::BuildDemoSpriteElf();
    ASSERT_TRUE(session.LoadElfBuffer(elf, "interrupt-scheduler.elf")) << session.LastError();
    ASSERT_TRUE(session.Start()) << session.LastError();

    auto& ee = session.Ee();
    constexpr ps2sdk::u32 kStatus = 12u;
    constexpr ps2sdk::u32 kCause = 13u;
    constexpr ps2sdk::u32 kIp2Im2 = 1u << 10;
    // addiu v0, zero, 0x1234 at the normal general exception vector.
    ee.Write32(0x80000180u, 0x24021234u);
    ee.SetCop0(kStatus, kIp2Im2 | 1u);
    ee.SetCop0(kCause, kIp2Im2);
    ee.SetInterruptsEnabled(true);

    ASSERT_TRUE(session.StepFrame(1u));
    EXPECT_EQ(ee.GetCop0(14u), 0x00100000u); // EPC is the first instruction boundary after Start().
    EXPECT_EQ(ee.GetGprU32(2u), 0x1234u);
    EXPECT_NE(ee.GetCop0(kStatus) & (1u << 1), 0u);
    EXPECT_NE(session.FormatDebugLog("INTC").find("Accepted EE interrupt"), std::string::npos);
}

} // namespace
