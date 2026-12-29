#pragma once

#include "ps2sdk/types.hpp"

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

}  // namespace ps2sdk::gif
