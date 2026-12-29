#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace ps2sdk::spu2 {

constexpr u32 kSampleRateHz = 48000;
constexpr std::size_t kCoreCount = 2;
constexpr std::size_t kVoicesPerCore = 24;
constexpr std::size_t kSpu2RamSize = 2u * 1024u * 1024u;  // 2 MB SPU2 RAM

struct Spu2Voice {
    u16 vol_left = 0;
    u16 vol_right = 0;
    u16 pitch = 0;
    u32 start_addr = 0;
    bool key_on = false;
};

struct Spu2State {
    std::array<std::array<Spu2Voice, kVoicesPerCore>, kCoreCount> cores{};
    std::vector<u8> ram = std::vector<u8>(kSpu2RamSize, 0);
    u64 underruns = 0;
    u64 frames_mixed = 0;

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

    [[nodiscard]] std::size_t ActiveVoiceCount() const noexcept {
        std::size_t count = 0;
        for (const auto& core : cores) {
            for (const auto& v : core) {
                if (v.key_on) ++count;
            }
        }
        return count;
    }

    bool WriteRam16(u32 byte_offset, u16 val) noexcept {
        if (byte_offset + 2 > ram.size()) return false;
        std::memcpy(ram.data() + byte_offset, &val, 2);
        return true;
    }

    [[nodiscard]] u16 ReadRam16(u32 byte_offset) const noexcept {
        if (byte_offset + 2 > ram.size()) return 0;
        u16 val = 0;
        std::memcpy(&val, ram.data() + byte_offset, 2);
        return val;
    }

    // Minimal stereo PCM frame mixer (outputs silence until ADPCM decode is implemented).
    std::size_t MixSamples(std::span<i16> stereo_out) noexcept {
        std::fill(stereo_out.begin(), stereo_out.end(), i16{0});
        const std::size_t frames = stereo_out.size() / 2;
        frames_mixed += frames;
        return frames;
    }
};

}  // namespace ps2sdk::spu2
