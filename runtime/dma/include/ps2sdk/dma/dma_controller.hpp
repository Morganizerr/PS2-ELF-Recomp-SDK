#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <utility>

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
    // EE DMAC global register offsets (relative to 0x1000E000).
    static constexpr u32 kDctrlOffset = 0x0000u;
    static constexpr u32 kDstatOffset = 0x0010u;
    static constexpr u32 kDpcrOffset  = 0x0020u;
    static constexpr u32 kChannelStatusMask = 0x03FFu;
    static constexpr u32 kBusErrorStatus = 1u << 15;
    static constexpr u32 kChannelMaskShift = 16u;
    static constexpr u32 kBusErrorMask = 1u << 31;
    static constexpr GuestAddress kDmacBase = 0x1000E000u;
    static constexpr GuestAddress kChannelBase = 0x10008000u;

    using TransferCallback = std::function<void(DmaChannelId, GuestAddress madr, u32 qwc)>;
    using Read64Callback = std::function<u64(GuestAddress addr)>;
    using InterruptCallback = std::function<void(bool asserted)>;

    void Reset() noexcept {
        channels_ = {};
        dctrl_ = 0;
        dstat_status_ = 0;
        dstat_mask_ = 0;
        bus_error_mask_ = false;
        dpcr_ = 0;
        UpdateInterruptLine();
    }

    void SetCallback(DmaChannelId id, TransferCallback cb) {
        const auto idx = static_cast<std::size_t>(id);
        if (idx < callbacks_.size()) callbacks_[idx] = std::move(cb);
    }

    void SetInterruptCallback(InterruptCallback cb) {
        interrupt_callback_ = std::move(cb);
        UpdateInterruptLine();
    }

    [[nodiscard]] u32 ReadDctrl() const noexcept { return dctrl_; }
    [[nodiscard]] u32 ReadDstat() const noexcept {
        return dstat_status_ | (dstat_mask_ << kChannelMaskShift) |
               (bus_error_mask_ ? kBusErrorMask : 0u);
    }
    [[nodiscard]] u32 ReadDpcr() const noexcept { return dpcr_; }
    [[nodiscard]] bool InterruptAsserted() const noexcept {
        return (dstat_status_ & dstat_mask_ & kChannelStatusMask) != 0 ||
               (bus_error_mask_ && (dstat_status_ & kBusErrorStatus) != 0);
    }

    // D_STAT status bits are write-one-to-clear; mask bits are write-one-to-toggle.
    void WriteDstat(u32 value) {
        dstat_status_ &= ~(value & (kChannelStatusMask | kBusErrorStatus));
        dstat_mask_ ^= (value >> kChannelMaskShift) & kChannelStatusMask;
        if ((value & kBusErrorMask) != 0u) bus_error_mask_ = !bus_error_mask_;
        UpdateInterruptLine();
    }
    void WriteDctrl(u32 value) { dctrl_ = value; }
    void WriteDpcr(u32 value) { dpcr_ = value; }
    void RaiseBusError() { dstat_status_ |= kBusErrorStatus; UpdateInterruptLine(); }

    // Minimal EE DMAC 32-bit MMIO register interface. Unsupported addresses are
    // rejected so the EE runtime can continue normal memory handling.
    [[nodiscard]] bool ReadMmio32(GuestAddress address, u32& value) const noexcept {
        if (address >= kDmacBase && address < kDmacBase + 0x30u) {
            switch (address - kDmacBase) {
                case kDctrlOffset: value = ReadDctrl(); return true;
                case kDstatOffset: value = ReadDstat(); return true;
                case kDpcrOffset: value = ReadDpcr(); return true;
                default: return false;
            }
        }
        std::size_t index = 0;
        u32 offset = 0;
        if (!DecodeChannelAddress(address, index, offset)) return false;
        const auto& ch = channels_[index];
        switch (offset) {
            case 0x00u: value = ch.chcr; return true;
            case 0x10u: value = ch.madr; return true;
            case 0x20u: value = ch.qwc; return true;
            case 0x30u: value = ch.tadr; return true;
            case 0x40u: value = ch.asr[0]; return true;
            case 0x50u: value = ch.asr[1]; return true;
            default: return false;
        }
    }

    bool WriteMmio32(GuestAddress address, u32 value) {
        if (address >= kDmacBase && address < kDmacBase + 0x30u) {
            switch (address - kDmacBase) {
                case kDctrlOffset: WriteDctrl(value); return true;
                case kDstatOffset: WriteDstat(value); return true;
                case kDpcrOffset: WriteDpcr(value); return true;
                default: return false;
            }
        }
        std::size_t index = 0;
        u32 offset = 0;
        if (!DecodeChannelAddress(address, index, offset)) return false;
        auto& ch = channels_[index];
        switch (offset) {
            case 0x00u:
                ch.chcr = value;
                if ((value & 0x100u) == 0u) return true;
                if (((value >> 2u) & 0x3u) == 1u) {
                    const bool completed = TriggerChainTransfer(
                        static_cast<DmaChannelId>(index), ch.tadr, read64_callback_);
                    if (completed) ch.chcr &= ~0x100u;
                    return true;
                }
                if (((value >> 2u) & 0x3u) == 0u) {
                    const bool completed = TriggerNormalTransfer(
                        static_cast<DmaChannelId>(index), ch.madr, ch.qwc);
                    if (completed) ch.chcr &= ~0x100u;
                    return true;
                }
                return true;
            case 0x10u: ch.madr = value; return true;
            case 0x20u: ch.qwc = value & 0xFFFFu; return true;
            case 0x30u: ch.tadr = value; return true;
            case 0x40u: ch.asr[0] = value; return true;
            case 0x50u: ch.asr[1] = value; return true;
            default: return false;
        }
    }

    void SetRead64Callback(Read64Callback callback) { read64_callback_ = std::move(callback); }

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
        CompleteChannel(idx);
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
        if (done) CompleteChannel(idx);
        return done;
    }

private:
    [[nodiscard]] static bool DecodeChannelAddress(
        GuestAddress address, std::size_t& index, u32& register_offset) noexcept {
        // The EE has non-uniform channel windows: IPU/SIF/Sprite channels
        // occupy 0x400-byte slots after the first three 0x1000-byte windows.
        constexpr std::array<GuestAddress, 10> bases = {
            0x10008000u, 0x10009000u, 0x1000A000u, 0x1000B000u,
            0x1000B400u, 0x1000C000u, 0x1000C400u, 0x1000C800u,
            0x1000D000u, 0x1000D400u};
        for (std::size_t i = 0; i < bases.size(); ++i) {
            if (address >= bases[i] && address < bases[i] + 0x60u) {
                index = i;
                register_offset = address - bases[i];
                return (register_offset & 0x0Fu) == 0u;
            }
        }
        return false;
    }

    void CompleteChannel(std::size_t idx) {
        if (idx < channels_.size()) {
            dstat_status_ |= (1u << idx);
            UpdateInterruptLine();
        }
    }

    void UpdateInterruptLine() {
        const bool asserted = InterruptAsserted();
        if (asserted != interrupt_asserted_) {
            interrupt_asserted_ = asserted;
            if (interrupt_callback_) interrupt_callback_(asserted);
        }
    }

    std::array<DmaChannel, 10> channels_{};
    std::array<TransferCallback, 10> callbacks_{};
    InterruptCallback interrupt_callback_{};
    u32 dctrl_ = 0;
    u32 dstat_status_ = 0;
    u32 dstat_mask_ = 0;
    bool bus_error_mask_ = false;
    u32 dpcr_ = 0;
    Read64Callback read64_callback_{};
    bool interrupt_asserted_ = false;
};

}  // namespace ps2sdk::dma
