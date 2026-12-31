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

enum class DmaTagId : u8 {
    Refe = 0,
    Cnt = 1,
    Next = 2,
    Ref = 3,
    Refs = 4,
    Call = 5,
    Ret = 6,
    End = 7,
};

struct DmaTag {
    u16 qwc = 0;
    u8 pce = 0;
    DmaTagId id = DmaTagId::End;
    bool irq = false;
    GuestAddress addr = 0;

    [[nodiscard]] static DmaTag Decode(u64 lo) noexcept {
        DmaTag t;
        t.qwc = static_cast<u16>(lo & 0xFFFFu);
        t.pce = static_cast<u8>((lo >> 26) & 0x3u);
        t.id = static_cast<DmaTagId>((lo >> 28) & 0x7u);
        t.irq = ((lo >> 31) & 1u) != 0;
        t.addr = static_cast<GuestAddress>((lo >> 32) & 0x7FFFFFF0u);
        return t;
    }
};

struct DmaChannel {
    u32 chcr = 0;
    GuestAddress madr = 0;
    u32 qwc = 0;   // Quadword count (16 bytes each)
    GuestAddress tadr = 0;
    std::array<GuestAddress, 2> asr{};
    u32 asp = 0;
    u64 transfers_completed = 0;
    u64 quadwords_transferred = 0;
};

class DmaController {
public:
    using TransferCallback = std::function<void(DmaChannelId, GuestAddress madr, u32 qwc)>;
    using Read64Callback = std::function<u64(GuestAddress addr)>;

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
        ch.quadwords_transferred += qwc;
        ch.qwc = 0;
        return true;
    }

    // Walk a PS2 source-chain DMA tag list in EE memory (capped by max_tags to prevent loops).
    bool TriggerChainTransfer(
        DmaChannelId id,
        GuestAddress tadr,
        const Read64Callback& read64,
        std::size_t max_tags = 1024) {
        const auto idx = static_cast<std::size_t>(id);
        if (idx >= channels_.size() || !read64) return false;

        auto& ch = channels_[idx];
        ch.tadr = tadr;
        ch.asp = 0;

        bool done = false;
        for (std::size_t i = 0; i < max_tags && !done; ++i) {
            const DmaTag tag = DmaTag::Decode(read64(ch.tadr));
            GuestAddress data_addr = 0;
            GuestAddress next_tadr = ch.tadr;

            switch (tag.id) {
                case DmaTagId::Refe:
                    data_addr = tag.addr;
                    done = true;
                    break;
                case DmaTagId::Cnt:
                    data_addr = ch.tadr + 16;
                    next_tadr = ch.tadr + 16 + static_cast<GuestAddress>(tag.qwc) * 16u;
                    break;
                case DmaTagId::Next:
                    data_addr = ch.tadr + 16;
                    next_tadr = tag.addr;
                    break;
                case DmaTagId::Ref:
                case DmaTagId::Refs:
                    data_addr = tag.addr;
                    next_tadr = ch.tadr + 16;
                    break;
                case DmaTagId::Call:
                    data_addr = ch.tadr + 16;
                    if (ch.asp < 2) {
                        ch.asr[ch.asp++] = ch.tadr + 16 + static_cast<GuestAddress>(tag.qwc) * 16u;
                    }
                    next_tadr = tag.addr;
                    break;
                case DmaTagId::Ret:
                    data_addr = ch.tadr + 16;
                    if (ch.asp > 0) {
                        next_tadr = ch.asr[--ch.asp];
                    } else {
                        done = true;
                    }
                    break;
                case DmaTagId::End:
                    data_addr = ch.tadr + 16;
                    done = true;
                    break;
            }

            if (tag.qwc > 0) {
                ch.madr = data_addr;
                ch.qwc = tag.qwc;
                if (callbacks_[idx]) {
                    callbacks_[idx](id, data_addr, tag.qwc);
                }
                ch.quadwords_transferred += tag.qwc;
                ch.qwc = 0;
            }
            ch.tadr = next_tadr;
        }
        ++ch.transfers_completed;
        return done;
    }

private:
    std::array<DmaChannel, 10> channels_{};
    std::array<TransferCallback, 10> callbacks_{};
};

}  // namespace ps2sdk::dma
