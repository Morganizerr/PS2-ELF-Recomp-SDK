#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <functional>
#include <span>

namespace ps2sdk::gif {

enum class GifMode : u8 {
    Packed = 0,
    RegList = 1,
    Image = 2,
    Disabled = 3,
};

struct GifTag {
    u16 nloop = 0;
    bool eop = false;
    bool pre = false;
    u16 prim = 0;
    GifMode flg = GifMode::Packed;
    u8 nreg = 0;   // 0 encodes 16 registers per GS spec
    u64 regs = 0;  // 4-bit register descriptors

    [[nodiscard]] u8 EffectiveNreg() const noexcept { return nreg == 0 ? 16 : nreg; }
    [[nodiscard]] u8 RegDescriptor(u8 index) const noexcept {
        return static_cast<u8>((regs >> ((index & 0xFu) * 4u)) & 0xFu);
    }

    [[nodiscard]] static GifTag Decode(u64 lo, u64 hi) noexcept {
        GifTag t;
        t.nloop = static_cast<u16>(lo & 0x7FFFu);
        t.eop = ((lo >> 15) & 1u) != 0;
        t.pre = ((lo >> 46) & 1u) != 0;
        t.prim = static_cast<u16>((lo >> 47) & 0x7FFu);
        t.flg = static_cast<GifMode>((lo >> 58) & 0x3u);
        t.nreg = static_cast<u8>((lo >> 60) & 0xFu);
        t.regs = hi;
        return t;
    }
};

struct GifDecodeStats {
    u64 tags_decoded = 0;
    u64 reg_writes_emitted = 0;
    u64 image_qwords = 0;
};

class GifPacketDecoder {
public:
    using RegWriteCallback = std::function<void(u8 gs_reg, u64 value)>;
    using ImageDataCallback = std::function<void(u64 lo, u64 hi)>;

    // Decodes a stream of 128-bit quadwords (represented as pairs of u64: lo, hi).
    static GifDecodeStats DecodeStream(
        std::span<const u64> qwords_u64,
        const RegWriteCallback& on_reg_write,
        const ImageDataCallback& on_image_qw = {}) {
        GifDecodeStats stats{};
        std::size_t idx = 0;
        while (idx + 1 < qwords_u64.size()) {
            const GifTag tag = GifTag::Decode(qwords_u64[idx], qwords_u64[idx + 1]);
            idx += 2;
            ++stats.tags_decoded;

            if (tag.pre && on_reg_write) {
                on_reg_write(0x00u, static_cast<u64>(tag.prim));  // GS PRIM
                ++stats.reg_writes_emitted;
            }

            if (tag.flg == GifMode::Packed) {
                const u8 nreg = tag.EffectiveNreg();
                for (u16 loop = 0; loop < tag.nloop; ++loop) {
                    for (u8 r = 0; r < nreg && idx + 1 < qwords_u64.size(); ++r) {
                        const u64 lo = qwords_u64[idx];
                        const u64 hi = qwords_u64[idx + 1];
                        idx += 2;
                        const u8 desc = tag.RegDescriptor(r);
                        if (desc == 0x0Eu) {  // A+D mode
                            const u8 addr = static_cast<u8>(hi & 0x7Fu);
                            if (on_reg_write) on_reg_write(addr, lo);
                            ++stats.reg_writes_emitted;
                        } else if (on_reg_write) {
                            on_reg_write(desc, lo);
                            ++stats.reg_writes_emitted;
                        }
                    }
                }
            } else if (tag.flg == GifMode::RegList) {
                const u8 nreg = tag.EffectiveNreg();
                const std::size_t total_regs = static_cast<std::size_t>(tag.nloop) * nreg;
                std::size_t emitted = 0;
                while (emitted < total_regs && idx < qwords_u64.size()) {
                    const u8 desc = tag.RegDescriptor(static_cast<u8>(emitted % nreg));
                    if (on_reg_write) on_reg_write(desc, qwords_u64[idx]);
                    ++stats.reg_writes_emitted;
                    ++idx;
                    ++emitted;
                }
                if ((idx & 1u) != 0) ++idx;  // pad to 128-bit quadword boundary
            } else if (tag.flg == GifMode::Image) {
                for (u16 loop = 0; loop < tag.nloop && idx + 1 < qwords_u64.size(); ++loop) {
                    if (on_image_qw) on_image_qw(qwords_u64[idx], qwords_u64[idx + 1]);
                    idx += 2;
                    ++stats.image_qwords;
                }
            }

            if (tag.eop) break;
        }
        return stats;
    }
};

}  // namespace ps2sdk::gif
