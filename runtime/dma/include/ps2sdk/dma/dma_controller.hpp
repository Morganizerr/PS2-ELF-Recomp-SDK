#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <functional>

namespace ps2sdk::dma {

enum class DmaChannelId : u32 {
    Vif0 = 0,
    Vif1 = 1,
    Gif = 2,
    IpuFrom = 3,
    IpuTo = 4,
    Sif0 = 5,
    Sif1 = 6,
    Sif2 = 7,
    SprFrom = 8,
    SprTo = 9,
};

struct DmaChannel {
    u32 chcr = 0;
    GuestAddress madr = 0;
    u32 qwc = 0;   // Quadword count (16 bytes each)
    GuestAddress tadr = 0;
    u64 transfers_completed = 0;
};

class DmaController {
public:
    using TransferCallback = std::function<void(DmaChannelId, GuestAddress madr, u32 qwc)>;

    void SetCallback(DmaChannelId id, TransferCallback cb) {
        callbacks_[static_cast<std::size_t>(id)] = std::move(cb);
    }

    DmaChannel& Channel(DmaChannelId id) noexcept {
        return channels_[static_cast<std::size_t>(id)];
    }

    bool TriggerNormalTransfer(DmaChannelId id, GuestAddress madr, u32 qwc) {
        const auto idx = static_cast<std::size_t>(id);
        if (idx >= channels_.size() || qwc == 0) return false;
        auto& ch = channels_[idx];
        ch.madr = madr;
        ch.qwc = qwc;
        if (callbacks_[idx]) {
            callbacks_[idx](id, madr, qwc);
        }
        ++ch.transfers_completed;
        ch.qwc = 0;
        return true;
    }

private:
    std::array<DmaChannel, 10> channels_{};
    std::array<TransferCallback, 10> callbacks_{};
};

}  // namespace ps2sdk::dma
