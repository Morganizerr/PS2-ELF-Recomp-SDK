#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <span>
#include <vector>

namespace ps2sdk::vu {

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

class VectorUnit {
public:
    VectorUnit(u32 id, std::size_t micro_mem_bytes, std::size_t data_mem_bytes);

    void Reset();
    [[nodiscard]] u32 Id() const noexcept { return id_; }

    // VF00 is hardwired to (0, 0, 0, 1) on PlayStation 2 VU0/VU1
    [[nodiscard]] Vec4 GetVf(u8 reg) const noexcept;
    void SetVf(u8 reg, Vec4 val, u8 mask = 0xF) noexcept;

    // VI00 is hardwired to 0
    [[nodiscard]] u16 GetVi(u8 reg) const noexcept;
    void SetVi(u8 reg, u16 val) noexcept;

    // Core vector arithmetic (mask bits: x=8, y=4, z=2, w=1)
    void VAdd(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VSub(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VMul(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;

    bool LoadMicroprogram(u32 byte_offset, std::span<const u8> code);
    [[nodiscard]] std::size_t MicroMemSize() const noexcept { return micro_mem_.size(); }
    [[nodiscard]] std::size_t DataMemSize() const noexcept { return data_mem_.size(); }

private:
    u32 id_ = 0;
    std::array<Vec4, 32> vf_{};
    std::array<u16, 16> vi_{};
    Vec4 acc_{};
    float q_ = 1.0f;
    float p_ = 0.0f;
    float i_ = 0.0f;
    std::vector<u8> micro_mem_;
    std::vector<u8> data_mem_;
};

}  // namespace ps2sdk::vu
