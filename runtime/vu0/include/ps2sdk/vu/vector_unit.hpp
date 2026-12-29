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

    // Special registers
    [[nodiscard]] Vec4 GetAcc() const noexcept { return acc_; }
    void SetAcc(Vec4 v, u8 mask = 0xF) noexcept;
    [[nodiscard]] float GetQ() const noexcept { return q_; }
    void SetQ(float v) noexcept { q_ = v; }
    [[nodiscard]] float GetP() const noexcept { return p_; }
    void SetP(float v) noexcept { p_ = v; }
    [[nodiscard]] float GetI() const noexcept { return i_; }
    void SetI(float v) noexcept { i_ = v; }

    // Core vector arithmetic (mask bits: x=8, y=4, z=2, w=1)
    void VAdd(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VSub(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VMul(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VAddBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask = 0xF) noexcept;
    void VSubBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask = 0xF) noexcept;
    void VMulBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask = 0xF) noexcept;
    void VMAdd(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;
    void VMSub(u8 fd, u8 fs, u8 ft, u8 mask = 0xF) noexcept;

    // Micro & Data memory access
    bool LoadMicroprogram(u32 byte_offset, std::span<const u8> code);
    [[nodiscard]] u32 ReadMicro32(u32 byte_offset) const noexcept;
    bool WriteData32(u32 byte_offset, u32 value) noexcept;
    [[nodiscard]] u32 ReadData32(u32 byte_offset) const noexcept;
    bool WriteDataVec4(u32 byte_offset, Vec4 v) noexcept;
    [[nodiscard]] Vec4 ReadDataVec4(u32 byte_offset) const noexcept;

    [[nodiscard]] std::size_t MicroMemSize() const noexcept { return micro_mem_.size(); }
    [[nodiscard]] std::size_t DataMemSize() const noexcept { return data_mem_.size(); }
    [[nodiscard]] u64 OpsExecuted() const noexcept { return ops_executed_; }

private:
    static float SelectLane(Vec4 v, u8 bc) noexcept;

    u32 id_ = 0;
    std::array<Vec4, 32> vf_{};
    std::array<u16, 16> vi_{};
    Vec4 acc_{};
    float q_ = 1.0f;
    float p_ = 0.0f;
    float i_ = 0.0f;
    u64 ops_executed_ = 0;
    std::vector<u8> micro_mem_;
    std::vector<u8> data_mem_;
};

}  // namespace ps2sdk::vu
