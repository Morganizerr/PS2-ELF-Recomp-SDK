#pragma once

#include "ps2sdk/types.hpp"

#include <array>

namespace ps2sdk::gs {

enum class GsReg : u8 {
    Prim = 0x00,
    Rgbaq = 0x01,
    Xyz2 = 0x05,
    Tex0_1 = 0x06,
    Alpha_1 = 0x42,
    Frame_1 = 0x4C,
    Zbuf_1 = 0x4E,
};

struct GsState {
    std::array<u64, 128> regs{};
    u64 primitive_submissions = 0;

    void WriteReg(u8 addr, u64 value) noexcept {
        if (addr < regs.size()) {
            regs[addr] = value;
            if (addr == static_cast<u8>(GsReg::Xyz2)) {
                ++primitive_submissions;
            }
        }
    }

    [[nodiscard]] u64 ReadReg(u8 addr) const noexcept {
        return addr < regs.size() ? regs[addr] : 0;
    }
};

}  // namespace ps2sdk::gs
