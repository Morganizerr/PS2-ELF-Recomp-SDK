#include "ps2sdk/vu/vector_unit.hpp"

#include <algorithm>
#include <cstring>

namespace ps2sdk::vu {

VectorUnit::VectorUnit(u32 id, std::size_t micro_mem_bytes, std::size_t data_mem_bytes)
    : id_(id), micro_mem_(micro_mem_bytes, 0), data_mem_(data_mem_bytes, 0) {
    Reset();
}

void VectorUnit::Reset() {
    vf_.fill(Vec4{});
    vf_[0] = Vec4{0.0f, 0.0f, 0.0f, 1.0f};
    vi_.fill(0);
    acc_ = Vec4{};
    q_ = 1.0f;
    p_ = 0.0f;
    i_ = 0.0f;
    ops_executed_ = 0;
    std::fill(micro_mem_.begin(), micro_mem_.end(), u8{0});
    std::fill(data_mem_.begin(), data_mem_.end(), u8{0});
}

float VectorUnit::SelectLane(Vec4 v, u8 bc) noexcept {
    switch (bc & 3u) {
        case 0: return v.x;
        case 1: return v.y;
        case 2: return v.z;
        default: return v.w;
    }
}

Vec4 VectorUnit::GetVf(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) return Vec4{0.0f, 0.0f, 0.0f, 1.0f};
    return vf_[reg];
}

void VectorUnit::SetVf(u8 reg, Vec4 val, u8 mask) noexcept {
    if (reg == 0 || reg >= 32) return;
    if (mask & 0x8) vf_[reg].x = val.x;
    if (mask & 0x4) vf_[reg].y = val.y;
    if (mask & 0x2) vf_[reg].z = val.z;
    if (mask & 0x1) vf_[reg].w = val.w;
}

void VectorUnit::SetAcc(Vec4 v, u8 mask) noexcept {
    if (mask & 0x8) acc_.x = v.x;
    if (mask & 0x4) acc_.y = v.y;
    if (mask & 0x2) acc_.z = v.z;
    if (mask & 0x1) acc_.w = v.w;
}

u16 VectorUnit::GetVi(u8 reg) const noexcept {
    if (reg == 0 || reg >= 16) return 0;
    return vi_[reg];
}

void VectorUnit::SetVi(u8 reg, u16 val) noexcept {
    if (reg == 0 || reg >= 16) return;
    vi_[reg] = val;
}

void VectorUnit::VAdd(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    SetVf(fd, Vec4{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}, mask);
    ++ops_executed_;
}

void VectorUnit::VSub(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    SetVf(fd, Vec4{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}, mask);
    ++ops_executed_;
}

void VectorUnit::VMul(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    SetVf(fd, Vec4{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w}, mask);
    ++ops_executed_;
}

void VectorUnit::VAddBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    SetVf(fd, Vec4{a.x + s, a.y + s, a.z + s, a.w + s}, mask);
    ++ops_executed_;
}

void VectorUnit::VSubBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    SetVf(fd, Vec4{a.x - s, a.y - s, a.z - s, a.w - s}, mask);
    ++ops_executed_;
}

void VectorUnit::VMulBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    SetVf(fd, Vec4{a.x * s, a.y * s, a.z * s, a.w * s}, mask);
    ++ops_executed_;
}

void VectorUnit::VMAdd(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    SetVf(fd, Vec4{acc_.x + a.x * b.x, acc_.y + a.y * b.y, acc_.z + a.z * b.z, acc_.w + a.w * b.w}, mask);
    ++ops_executed_;
}

void VectorUnit::VMSub(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    SetVf(fd, Vec4{acc_.x - a.x * b.x, acc_.y - a.y * b.y, acc_.z - a.z * b.z, acc_.w - a.w * b.w}, mask);
    ++ops_executed_;
}

bool VectorUnit::LoadMicroprogram(u32 byte_offset, std::span<const u8> code) {
    if (byte_offset > micro_mem_.size() || code.size() > micro_mem_.size() - byte_offset) {
        return false;
    }
    if (!code.empty()) {
        std::memcpy(micro_mem_.data() + byte_offset, code.data(), code.size());
    }
    return true;
}

u32 VectorUnit::ReadMicro32(u32 byte_offset) const noexcept {
    if (byte_offset + 4 > micro_mem_.size()) return 0;
    u32 v = 0;
    std::memcpy(&v, micro_mem_.data() + byte_offset, 4);
    return v;
}

bool VectorUnit::WriteData32(u32 byte_offset, u32 value) noexcept {
    if (byte_offset + 4 > data_mem_.size()) return false;
    std::memcpy(data_mem_.data() + byte_offset, &value, 4);
    return true;
}

u32 VectorUnit::ReadData32(u32 byte_offset) const noexcept {
    if (byte_offset + 4 > data_mem_.size()) return 0;
    u32 v = 0;
    std::memcpy(&v, data_mem_.data() + byte_offset, 4);
    return v;
}

bool VectorUnit::WriteDataVec4(u32 byte_offset, Vec4 v) noexcept {
    if (byte_offset + 16 > data_mem_.size()) return false;
    std::memcpy(data_mem_.data() + byte_offset, &v, 16);
    return true;
}

Vec4 VectorUnit::ReadDataVec4(u32 byte_offset) const noexcept {
    Vec4 v{};
    if (byte_offset + 16 <= data_mem_.size()) {
        std::memcpy(&v, data_mem_.data() + byte_offset, 16);
    }
    return v;
}

}  // namespace ps2sdk::vu
