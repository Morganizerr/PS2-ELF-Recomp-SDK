#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <cstdint>

namespace ps2sdk::spu2 {

constexpr u32 kSampleRateHz = 48000;
constexpr std::size_t kCoreCount = 2;
constexpr std::size_t kVoicesPerCore = 24;

struct Spu2Voice {
    u16 vol_left = 0;
    u16 vol_right = 0;
    u16 pitch = 0;
    u32 start_addr = 0;
    bool key_on = false;
};

struct Spu2State {
    std::array<std::array<Spu2Voice, kVoicesPerCore>, kCoreCount> cores{};
    u64 underruns = 0;

    void KeyOn(std::size_t core, std::size_t voice) noexcept {
        if (core < kCoreCount && voice < kVoicesPerCore) {
            cores[core][voice].key_on = true;
        }
    }

    void KeyOff(std::size_t core, std::size_t voice) noexcept {
        if (core < kCoreCount && voice < kVoicesPerCore) {
            cores[core][voice].key_on = false;
        }
    }
};

}  // namespace ps2sdk::spu2
