#include "ps2sdk/ee/ee_runtime.hpp"

#include <gtest/gtest.h>

namespace {

TEST(V0182InterruptAcceptance, RequiresEnabledInterruptLineAndGlobalEnable) {
    ps2sdk::ee::EeRuntime ee;
    constexpr ps2sdk::u32 kStatus = 12u;
    constexpr ps2sdk::u32 kCause = 13u;
    constexpr ps2sdk::u32 kIp2 = 1u << 10;
    constexpr ps2sdk::u32 kIm2 = 1u << 10;

    ee.SetCop0(kStatus, kIm2);
    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true); // EIE alone is insufficient without IE.
    EXPECT_FALSE(ee.HasAcceptableInterrupt());

    ee.SetCop0(kStatus, kIm2 | 1u);
    EXPECT_TRUE(ee.HasAcceptableInterrupt());
}

TEST(V0182InterruptAcceptance, MasksDisabledPendingLines) {
    ps2sdk::ee::EeRuntime ee;
    constexpr ps2sdk::u32 kStatus = 12u;
    constexpr ps2sdk::u32 kCause = 13u;
    constexpr ps2sdk::u32 kIp2 = 1u << 10;

    ee.SetCop0(kStatus, 0u);
    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true);
    EXPECT_FALSE(ee.HasAcceptableInterrupt());
}

TEST(V0182InterruptAcceptance, BlocksInterruptDuringExceptionOrErrorLevel) {
    ps2sdk::ee::EeRuntime ee;
    constexpr ps2sdk::u32 kStatus = 12u;
    constexpr ps2sdk::u32 kCause = 13u;
    constexpr ps2sdk::u32 kIp2 = 1u << 10;
    constexpr ps2sdk::u32 kIm2 = 1u << 10;

    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true);
    ee.SetCop0(kStatus, kIm2 | 1u | (1u << 1));
    EXPECT_FALSE(ee.HasAcceptableInterrupt());
    ee.SetCop0(kStatus, kIm2 | 1u | (1u << 2));
    EXPECT_FALSE(ee.HasAcceptableInterrupt());
}

TEST(V0182InterruptAcceptance, DiDisablesAndEiReEnablesAcceptance) {
    ps2sdk::ee::EeRuntime ee;
    constexpr ps2sdk::u32 kStatus = 12u;
    constexpr ps2sdk::u32 kCause = 13u;
    constexpr ps2sdk::u32 kIp2 = 1u << 10;
    constexpr ps2sdk::u32 kIm2 = 1u << 10;

    ee.SetCop0(kStatus, kIm2 | 1u);
    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true);
    EXPECT_TRUE(ee.HasAcceptableInterrupt());
    ee.SetInterruptsEnabled(false);
    EXPECT_FALSE(ee.HasAcceptableInterrupt());
    ee.SetInterruptsEnabled(true);
    EXPECT_TRUE(ee.HasAcceptableInterrupt());
}

}  // namespace
