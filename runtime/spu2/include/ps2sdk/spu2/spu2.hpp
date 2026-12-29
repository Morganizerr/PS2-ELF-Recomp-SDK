#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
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

enum class AdsrPhase : u8 {
    Off = 0,
    Attack = 1,
    Decay = 2,
    Sustain = 3,
    Release = 4,
};

struct Spu2Voice {
    u16 vol_left = 0x3FFF;
    u16 vol_right = 0x3FFF;
    u16 pitch = 0x1000;  // 0x1000 = 1.0x (48 kHz)
    u32 start_addr = 0;
    u32 current_addr = 0;
    bool key_on = false;
    AdsrPhase phase = AdsrPhase::Off;
    i32 env_level = 0;  // 0..32767
    i32 hist1 = 0;
    i32 hist2 = 0;
    std::array<i16, 28> pcm_block{};
    u32 sample_phase = 0;  // 16.16 fixed-point index inside current 28-sample block
    bool block_loaded = false;
};

struct Spu2State {
    std::array<std::array<Spu2Voice, kVoicesPerCore>, kCoreCount> cores{};
    std::vector<u8> ram = std::vector<u8>(kSpu2RamSize, 0);
    u64 underruns = 0;
    u64 frames_mixed = 0;
    u64 adpcm_blocks_decoded = 0;

    // Decode a single 16-byte Sony PS2 VAG/ADPCM block into 28 signed 16-bit PCM samples.
    // Returns loop flags byte (bit 0 = end, bit 1 = loop, bit 2 = loop start).
    static u8 DecodeAdpcmBlock(const u8 block[16], i16 out_samples[28], i32& hist1, i32& hist2) noexcept {
        static constexpr i32 kFilterPos[5] = {0, 60, 115, 98, 122};
        static constexpr i32 kFilterNeg[5] = {0, 0, -52, -55, -60};

        const i32 shift = block[0] & 0x0Fu;
        const i32 predict = std::min<i32>((block[0] >> 4) & 0x0Fu, 4);
        const u8 flags = block[1];

        for (int i = 0; i < 14; ++i) {
            const u8 byte = block[2 + i];
            for (int n = 0; n < 2; ++n) {
                i32 nib = (n == 0) ? (byte & 0x0Fu) : ((byte >> 4) & 0x0Fu);
                if (nib >= 8) nib -= 16;  // sign-extend 4-bit nibble
                const i32 scaled = (nib << 12) >> shift;
                const i32 sample = scaled + ((hist1 * kFilterPos[predict] + hist2 * kFilterNeg[predict] + 32) >> 6);
                const i32 clamped = std::clamp(sample, -32768, 32767);
                out_samples[i * 2 + n] = static_cast<i16>(clamped);
                hist2 = hist1;
                hist1 = clamped;
            }
        }
        return flags;
    }

    void KeyOn(std::size_t core, std::size_t voice) noexcept {
        if (core < kCoreCount && voice < kVoicesPerCore) {
            auto& v = cores[core][voice];
            v.key_on = true;
            v.current_addr = v.start_addr & ~0xFu;
            v.hist1 = 0;
            v.hist2 = 0;
            v.sample_phase = 0;
            v.block_loaded = false;
            v.phase = AdsrPhase::Attack;
            v.env_level = 32767;  // Immediate attack default for deterministic PCM mixing
        }
    }

    void KeyOff(std::size_t core, std::size_t voice) noexcept {
        if (core < kCoreCount && voice < kVoicesPerCore) {
            auto& v = cores[core][voice];
            v.key_on = false;
            v.phase = AdsrPhase::Release;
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

    bool WriteRamBlock(u32 byte_offset, std::span<const u8> data) noexcept {
        if (byte_offset > ram.size() || data.size() > ram.size() - byte_offset) return false;
        if (!data.empty()) std::memcpy(ram.data() + byte_offset, data.data(), data.size());
        return true;
    }

    // Mix active ADPCM voices with pitch accumulation & volume into interleaved stereo PCM.
    std::size_t MixSamples(std::span<i16> stereo_out) noexcept {
        const std::size_t frames = stereo_out.size() / 2;
        for (std::size_t f = 0; f < frames; ++f) {
            i32 mix_l = 0;
            i32 mix_r = 0;

            for (auto& core : cores) {
                for (auto& v : core) {
                    if (!v.key_on && v.phase != AdsrPhase::Release) continue;
                    if (!v.block_loaded) {
                        if (v.current_addr + 16 > ram.size()) {
                            v.key_on = false;
                            v.phase = AdsrPhase::Off;
                            continue;
                        }
                        const u8 flags = DecodeAdpcmBlock(
                            ram.data() + v.current_addr, v.pcm_block.data(), v.hist1, v.hist2);
                        ++adpcm_blocks_decoded;
                        v.block_loaded = true;
                        if (flags & 0x01u) {
                            v.current_addr = v.start_addr & ~0xFu;
                            if ((flags & 0x02u) == 0) {
                                v.key_on = false;
                                v.phase = AdsrPhase::Off;
                            }
                        } else {
                            v.current_addr += 16;
                        }
                    }

                    const u32 idx = std::min<u32>(v.sample_phase >> 16, 27u);
                    const i32 s = static_cast<i32>(v.pcm_block[idx]);
                    const i32 env = v.env_level;
                    const i32 vl = static_cast<i32>(v.vol_left & 0x3FFFu);
                    const i32 vr = static_cast<i32>(v.vol_right & 0x3FFFu);
                    mix_l += static_cast<i32>((static_cast<i64>(s) * env * vl) >> 29);
                    mix_r += static_cast<i32>((static_cast<i64>(s) * env * vr) >> 29);

                    if (v.phase == AdsrPhase::Release) {
                        v.env_level = std::max<i32>(0, v.env_level - 256);
                        if (v.env_level == 0) v.phase = AdsrPhase::Off;
                    }

                    const u32 step = static_cast<u32>(v.pitch) << 4;  // 0x1000 -> 0x10000 (1.0 sample/frame)
                    v.sample_phase += step;
                    if ((v.sample_phase >> 16) >= 28u) {
                        v.sample_phase &= 0xFFFFu;
                        v.block_loaded = false;
                    }
                }
            }

            stereo_out[f * 2] = static_cast<i16>(std::clamp(mix_l, -32768, 32767));
            stereo_out[f * 2 + 1] = static_cast<i16>(std::clamp(mix_r, -32768, 32767));
        }
        frames_mixed += frames;
        return frames;
    }
};

}  // namespace ps2sdk::spu2
