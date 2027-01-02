#include "ps2sdk/ee/ee_scheduler.hpp"

#include <gtest/gtest.h>

namespace {

TEST(EeScheduler, PreservesPcAcrossSlicesAndExecutesBranchDelaySlot) {
    using namespace ps2sdk;
    using namespace ps2sdk::ee;
    EeRuntime runtime(2u * 1024u * 1024u);
    constexpr GuestAddress base = 0x1000u;
    constexpr GuestAddress sentinel = 0xFFFFFFFCu;
    runtime.Write32(base + 0u, 0x24080001u);  // addiu t0, zero, 1
    runtime.Write32(base + 4u, 0x11080002u);  // beq t0, t0, +2
    runtime.Write32(base + 8u, 0x24090007u);  // delay slot: t1 = 7
    runtime.Write32(base + 12u, 0x240A0009u); // skipped: t2 = 9
    runtime.Write32(base + 16u, 0x03E00008u); // jr ra
    runtime.Write32(base + 20u, 0x00000000u); // delay slot
    runtime.SetGprU32(31u, sentinel);

    EeScheduler scheduler(runtime);
    scheduler.Start(base);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), base + 4u);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), base + 8u);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), base + 16u);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), base + 20u);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), sentinel);
    EXPECT_EQ(scheduler.RunSlice(1u, sentinel).reason,
              EeSliceStopReason::SentinelReached);
    EXPECT_EQ(runtime.GetGprU32(9u), 7u);
    EXPECT_EQ(runtime.GetGprU32(10u), 0u);
    EXPECT_EQ(scheduler.TotalInstructions(), 5u);
}

} // namespace


TEST(EeScheduler, ZeroBudgetDoesNotMutateGuestState) {
    using namespace ps2sdk;
    using namespace ps2sdk::ee;
    EeRuntime runtime(2u * 1024u * 1024u);
    constexpr GuestAddress base = 0x2000u;
    runtime.Write32(base, 0x2408002Au); // addiu t0, zero, 42
    EeScheduler scheduler(runtime);
    scheduler.Start(base);

    const auto result = scheduler.RunSlice(0u);
    EXPECT_EQ(result.reason, EeSliceStopReason::BudgetExhausted);
    EXPECT_EQ(result.instructions_executed, 0u);
    EXPECT_EQ(result.pc, base);
    EXPECT_EQ(runtime.GetPc(), base);
    EXPECT_EQ(runtime.GetGprU32(8u), 0u);
    EXPECT_EQ(scheduler.TotalInstructions(), 0u);
}

TEST(EeScheduler, ExplicitStopIsNotReportedAsSentinelReturn) {
    using namespace ps2sdk;
    using namespace ps2sdk::ee;
    EeRuntime runtime(2u * 1024u * 1024u);
    EeScheduler scheduler(runtime);
    scheduler.Start(0x3000u);
    scheduler.Stop();

    const auto result = scheduler.RunSlice(8u, 0xFFFFFFFCu);
    EXPECT_EQ(result.reason, EeSliceStopReason::Stopped);
    EXPECT_EQ(result.instructions_executed, 0u);
    EXPECT_EQ(result.pc, 0x3000u);
}


TEST(EeScheduler, DispatchesRegisteredRecompiledFunctionAtEntryPoint) {
    using namespace ps2sdk;
    using namespace ps2sdk::ee;
    EeRuntime runtime(2u * 1024u * 1024u);
    constexpr GuestAddress entry = 0x4000u;
    constexpr GuestAddress sentinel = 0xFFFFFFFCu;
    runtime.RegisterFunction(entry, [](EeRuntime& ee) {
        ee.SetGprU32(8u, 42u);
    });
    runtime.SetGprU32(31u, sentinel);

    EeScheduler scheduler(runtime);
    scheduler.Start(entry);
    const auto result = scheduler.RunSlice(8u, sentinel);

    EXPECT_EQ(result.reason, EeSliceStopReason::SentinelReached);
    EXPECT_EQ(result.instructions_executed, 1u);
    EXPECT_EQ(runtime.GetGprU32(8u), 42u);
    EXPECT_EQ(result.pc, sentinel);
    EXPECT_FALSE(scheduler.IsRunning());
}


TEST(EeScheduler, ResumePreservesPcAndCumulativeInstructionCount) {
    using namespace ps2sdk;
    using namespace ps2sdk::ee;
    EeRuntime runtime(2u * 1024u * 1024u);
    constexpr GuestAddress base = 0x5000u;
    runtime.Write32(base + 0u, 0x24080001u); // addiu t0, zero, 1
    runtime.Write32(base + 4u, 0x25080001u); // addiu t0, t0, 1
    EeScheduler scheduler(runtime);
    scheduler.Start(base);
    const auto first = scheduler.RunSlice(1u);
    ASSERT_EQ(first.instructions_executed, 1u);
    ASSERT_EQ(runtime.GetPc(), base + 4u);
    scheduler.Stop();
    scheduler.Resume();
    const auto second = scheduler.RunSlice(1u);
    EXPECT_EQ(second.instructions_executed, 1u);
    EXPECT_EQ(runtime.GetPc(), base + 8u);
    EXPECT_EQ(runtime.GetGprU32(8u), 2u);
    EXPECT_EQ(scheduler.TotalInstructions(), 2u);
}
