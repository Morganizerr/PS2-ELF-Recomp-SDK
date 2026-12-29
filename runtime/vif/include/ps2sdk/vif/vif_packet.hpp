#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <functional>
#include <span>

namespace ps2sdk::vif {

enum class VifCmd : u8 {
    Nop = 0x00,
    Stcycl = 0x01,
    Offset = 0x02,
    Base = 0x03,
    Itop = 0x04,
    Stmod = 0x05,
    Mskpath3 = 0x06,
    Mark = 0x07,
    Flushe = 0x10,
    Flush = 0x11,
    Flusha = 0x13,
    Mscal = 0x14,
    Mscalf = 0x15,
    Mscnt = 0x17,
    Stmask = 0x20,
    Strow = 0x30,
    Stcol = 0x31,
    Mpg = 0x4A,
    Direct = 0x50,
    DirectHL = 0x51,
};

struct VifCode {
    u16 imm = 0;
    u8 num = 0;
    u8 cmd = 0;
    bool irq = false;

    [[nodiscard]] bool IsUnpack() const noexcept { return (cmd & 0x60u) == 0x60u; }
    [[nodiscard]] u8 UnpackFormat() const noexcept { return static_cast<u8>(cmd & 0x0Fu); }
    [[nodiscard]] u16 EffectiveNum() const noexcept { return num == 0 ? 256 : num; }

    [[nodiscard]] static VifCode Decode(u32 word) noexcept {
        VifCode c;
        c.imm = static_cast<u16>(word & 0xFFFFu);
        c.num = static_cast<u8>((word >> 16) & 0xFFu);
        c.cmd = static_cast<u8>((word >> 24) & 0x7Fu);
        c.irq = ((word >> 31) & 1u) != 0;
        return c;
    }
};

struct VifState {
    u8 cycle_cl = 0;
    u8 cycle_wl = 0;
    u16 base = 0;
    u16 offset = 0;
    u16 itop = 0;
    u8 mode = 0;
    u16 mark = 0;
    u32 mask = 0;
    bool mskpath3 = false;
    std::array<u32, 4> row{};
    std::array<u32, 4> col{};
    u64 commands_processed = 0;
    u64 mpg_words_uploaded = 0;
    u64 unpack_words_processed = 0;
    u64 mscal_count = 0;
};

class VifPacketDecoder {
public:
    using MpgCallback = std::function<void(u32 byte_offset, std::span<const u32> code_words)>;
    using MscalCallback = std::function<void(u32 start_byte_offset)>;
    using DirectCallback = std::function<void(std::span<const u32> gif_words)>;

    static std::size_t DecodeWords(
        std::span<const u32> words,
        VifState& state,
        const MpgCallback& on_mpg = {},
        const MscalCallback& on_mscal = {},
        const DirectCallback& on_direct = {}) {
        std::size_t i = 0;
        while (i < words.size()) {
            const VifCode code = VifCode::Decode(words[i++]);
            ++state.commands_processed;

            if (code.IsUnpack()) {
                const u8 vn = static_cast<u8>((code.cmd >> 2) & 0x3u);  // 0..3 -> 1..4 components
                const u8 vl = static_cast<u8>(code.cmd & 0x3u);         // 0=32b,1=16b,2=8b,3=5+5+5+1
                const u32 comp = static_cast<u32>(vn) + 1u;
                const u32 bits_per_comp = (vl == 0) ? 32u : (vl == 1 ? 16u : (vl == 2 ? 8u : 16u));
                const u32 total_bits = static_cast<u32>(code.EffectiveNum()) * comp * bits_per_comp;
                const std::size_t payload_words = (vl == 3)
                    ? static_cast<std::size_t>((code.EffectiveNum() * 2u + 3u) / 4u)
                    : static_cast<std::size_t>((total_bits + 31u) / 32u);
                const std::size_t avail = (i + payload_words <= words.size()) ? payload_words : (words.size() - i);
                state.unpack_words_processed += avail;
                i += avail;
                continue;
            }

            switch (static_cast<VifCmd>(code.cmd)) {
                case VifCmd::Nop:
                case VifCmd::Flushe:
                case VifCmd::Flush:
                case VifCmd::Flusha:
                    break;
                case VifCmd::Stcycl:
                    state.cycle_cl = static_cast<u8>(code.imm & 0xFFu);
                    state.cycle_wl = static_cast<u8>((code.imm >> 8) & 0xFFu);
                    break;
                case VifCmd::Offset:
                    state.offset = static_cast<u16>(code.imm & 0x3FFu);
                    break;
                case VifCmd::Base:
                    state.base = static_cast<u16>(code.imm & 0x3FFu);
                    break;
                case VifCmd::Itop:
                    state.itop = static_cast<u16>(code.imm & 0x3FFu);
                    break;
                case VifCmd::Stmod:
                    state.mode = static_cast<u8>(code.imm & 0x3u);
                    break;
                case VifCmd::Mskpath3:
                    state.mskpath3 = (code.imm & 0x8000u) != 0;
                    break;
                case VifCmd::Mark:
                    state.mark = code.imm;
                    break;
                case VifCmd::Mscal:
                case VifCmd::Mscalf:
                    ++state.mscal_count;
                    if (on_mscal) on_mscal(static_cast<u32>(code.imm) * 8u);
                    break;
                case VifCmd::Mscnt:
                    ++state.mscal_count;
                    if (on_mscal) on_mscal(0xFFFFFFFFu);
                    break;
                case VifCmd::Stmask:
                    if (i < words.size()) state.mask = words[i++];
                    break;
                case VifCmd::Strow:
                    for (std::size_t r = 0; r < 4 && i < words.size(); ++r) state.row[r] = words[i++];
                    break;
                case VifCmd::Stcol:
                    for (std::size_t c = 0; c < 4 && i < words.size(); ++c) state.col[c] = words[i++];
                    break;
                case VifCmd::Mpg: {
                    const std::size_t nwords = static_cast<std::size_t>(code.EffectiveNum()) * 2u;
                    const std::size_t avail = (i + nwords <= words.size()) ? nwords : (words.size() - i);
                    state.mpg_words_uploaded += avail;
                    if (on_mpg && avail > 0) {
                        on_mpg(static_cast<u32>(code.imm) * 8u, words.subspan(i, avail));
                    }
                    i += avail;
                    break;
                }
                case VifCmd::Direct:
                case VifCmd::DirectHL: {
                    const std::size_t qwc = (code.imm == 0) ? 65536u : static_cast<std::size_t>(code.imm);
                    const std::size_t nwords = qwc * 4u;
                    const std::size_t avail = (i + nwords <= words.size()) ? nwords : (words.size() - i);
                    if (on_direct && avail > 0) {
                        on_direct(words.subspan(i, avail));
                    }
                    i += avail;
                    break;
                }
                default:
                    break;
            }
        }
        return i;
    }
};

}  // namespace ps2sdk::vif
