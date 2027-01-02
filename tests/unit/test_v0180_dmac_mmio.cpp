#include "ps2sdk/dma/dma_controller.hpp"

#include <gtest/gtest.h>

using ps2sdk::dma::DmaChannelId;
using ps2sdk::dma::DmaController;

TEST(DmaControllerV0179, CompletionSetsStatusAndMaskToggleAssertsInterrupt) {
    DmaController dma;
    bool line = false;
    int transitions = 0;
    dma.SetInterruptCallback([&](bool asserted) { line = asserted; ++transitions; });

    ASSERT_TRUE(dma.TriggerNormalTransfer(DmaChannelId::Vif0, 0x1000u, 2u));
    EXPECT_EQ(dma.ReadDstat() & 1u, 1u);
    EXPECT_FALSE(line); // status is pending but its mask is disabled

    dma.WriteDstat(1u << (DmaController::kChannelMaskShift + 0u));
    EXPECT_TRUE(line);
    EXPECT_TRUE(dma.InterruptAsserted());
    EXPECT_EQ(transitions, 1);

    dma.WriteDstat(1u); // write-one-to-clear channel 0 status
    EXPECT_FALSE(line);
    EXPECT_EQ(dma.ReadDstat() & 1u, 0u);
    EXPECT_EQ(transitions, 2);
}

TEST(DmaControllerV0179, DctrlAndDpcrRoundTrip) {
    DmaController dma;
    dma.WriteDctrl(0x00000001u);
    dma.WriteDpcr(0x0FFFFFFFu);
    EXPECT_EQ(dma.ReadDctrl(), 0x00000001u);
    EXPECT_EQ(dma.ReadDpcr(), 0x0FFFFFFFu);
}

TEST(DmaControllerV0179, ChainCompletionRaisesChannelStatus) {
    DmaController dma;
    auto read64 = [](ps2sdk::GuestAddress addr) -> ps2sdk::u64 {
        // END tag, zero QWC. The controller can finish without data callback.
        (void)addr;
        return static_cast<ps2sdk::u64>(7u) << 28;
    };
    ASSERT_TRUE(dma.TriggerChainTransfer(DmaChannelId::Gif, 0x2000u, read64));
    EXPECT_NE(dma.ReadDstat() & (1u << 2), 0u);
}

TEST(DmaControllerV0180, EeMmioChannelRegistersTriggerAndClearStart) {
    DmaController dma;
    u32 callback_qwc = 0;
    dma.SetCallback(DmaChannelId::Gif, [&](DmaChannelId, ps2sdk::GuestAddress, u32 qwc) {
        callback_qwc = qwc;
    });
    EXPECT_TRUE(dma.WriteMmio32(0x1000A010u, 0x00110000u)); // GIF MADR
    EXPECT_TRUE(dma.WriteMmio32(0x1000A020u, 7u));          // GIF QWC
    EXPECT_TRUE(dma.WriteMmio32(0x1000A000u, 0x101u));      // STR + normal
    EXPECT_EQ(callback_qwc, 7u);
    u32 chcr = 0;
    ASSERT_TRUE(dma.ReadMmio32(0x1000A000u, chcr));
    EXPECT_EQ(chcr & 0x100u, 0u); // completed transfer clears STR
    u32 dstat = 0;
    ASSERT_TRUE(dma.ReadMmio32(0x1000E010u, dstat));
    EXPECT_NE(dstat & (1u << 2u), 0u);
}

TEST(DmaControllerV0180, BusErrorInterruptRequiresBusErrorMask) {
    DmaController dma;
    bool line = false;
    dma.SetInterruptCallback([&](bool asserted) { line = asserted; });
    // A bus-error status without BEIM must not assert the interrupt line.
    dma.RaiseBusError();
    EXPECT_FALSE(line);
    dma.WriteDstat(DmaController::kBusErrorMask); // toggle BEIM on
    EXPECT_TRUE(line);
    dma.WriteDstat(DmaController::kBusErrorStatus); // W1C BEIS
    EXPECT_FALSE(line);
}

TEST(DmaControllerV0180, MmioRejectsUnknownAndMisalignedRegisters) {
    DmaController dma;
    u32 value = 0;
    EXPECT_FALSE(dma.ReadMmio32(0x1000A004u, value));
    EXPECT_FALSE(dma.WriteMmio32(0x1000F000u, 1u));
}
