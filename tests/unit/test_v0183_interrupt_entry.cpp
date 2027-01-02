#include "ps2sdk/ee/ee_runtime.hpp"
#include <gtest/gtest.h>

namespace {
constexpr ps2sdk::u32 kStatus = 12u;
constexpr ps2sdk::u32 kCause = 13u;
constexpr ps2sdk::u32 kIp2 = 1u << 10;
constexpr ps2sdk::u32 kIm2 = 1u << 10;
constexpr ps2sdk::u32 kExl = 1u << 1;
constexpr ps2sdk::u32 kBev = 1u << 22;

void ArmInterrupt(ps2sdk::ee::EeRuntime& ee, ps2sdk::u32 extra_status = 0) {
    ee.SetCop0(kStatus, kIm2 | 1u | extra_status);
    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true);
}

TEST(V0183InterruptEntry, EntersNormalVectorAndSetsEpcExl) {
    ps2sdk::ee::EeRuntime ee;
    ee.SetPc(0x00123400u);
    ArmInterrupt(ee);
    EXPECT_TRUE(ee.TryAcceptInterrupt());
    EXPECT_EQ(ee.GetPc(), 0x80000180u);
    EXPECT_EQ(ee.GetCop0(14), 0x00123400u);
    EXPECT_NE(ee.GetCop0(kStatus) & kExl, 0u);
    EXPECT_EQ(ee.GetCop0(kStatus) & (1u << 2), 0u); // entry must not set ERL
    EXPECT_EQ(ee.GetCop0(kStatus) & 1u, 1u); // IE is preserved while EXL blocks nesting
    EXPECT_EQ(ee.GetCop0(kCause) & 0x7Cu, 0u); // ExcCode=Interrupt (0)
    EXPECT_FALSE(ee.TryAcceptInterrupt());
}

TEST(V0183InterruptEntry, UsesBootstrapVectorWhenBevIsSet) {
    ps2sdk::ee::EeRuntime ee;
    ee.SetPc(0x00100000u);
    ArmInterrupt(ee, kBev);
    EXPECT_TRUE(ee.TryAcceptInterrupt());
    EXPECT_EQ(ee.GetPc(), 0xBFC00380u);
}

TEST(V0183InterruptEntry, ReturnsFalseWhenMasked) {
    ps2sdk::ee::EeRuntime ee;
    ee.SetPc(0x1000u);
    ee.SetCop0(kStatus, 0u);
    ee.SetCop0(kCause, kIp2);
    ee.SetInterruptsEnabled(true);
    EXPECT_FALSE(ee.TryAcceptInterrupt());
    EXPECT_EQ(ee.GetPc(), 0x1000u);
}
}  // namespace
