#include "ps2sdk/vu/vector_unit.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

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
    mac_flags_ = 0;
    status_flags_ = VuStatusFlags{};
    clip_flags_ = 0;
    micro_pc_ = 0;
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

void VectorUnit::UpdateMacFlags(Vec4 v, u8 mask) noexcept {
    u32 flags = 0;
    const float lanes[4] = {v.x, v.y, v.z, v.w};
    const u8 bits[4] = {0x8, 0x4, 0x2, 0x1};
    bool any_z = false;
    bool any_s = false;
    bool any_o = false;
    for (int lane = 0; lane < 4; ++lane) {
        if ((mask & bits[lane]) == 0) continue;
        const float val = lanes[lane];
        if (val == 0.0f) {
            flags |= (1u << (3 - lane));
            any_z = true;
        }
        if (std::signbit(val) && val != 0.0f) {
            flags |= (1u << (7 - lane));
            any_s = true;
        }
        if (!std::isfinite(val)) {
            flags |= (1u << (15 - lane));
            any_o = true;
        }
    }
    mac_flags_ = flags;
    status_flags_.zero = any_z;
    status_flags_.sign = any_s;
    status_flags_.overflow = status_flags_.overflow || any_o;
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
    const Vec4 r{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VSub(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VMul(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VAddBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    const Vec4 r{a.x + s, a.y + s, a.z + s, a.w + s};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VSubBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    const Vec4 r{a.x - s, a.y - s, a.z - s, a.w - s};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VMulBC(u8 fd, u8 fs, u8 ft, u8 bc, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const float s = SelectLane(GetVf(ft), bc);
    const Vec4 r{a.x * s, a.y * s, a.z * s, a.w * s};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VMAdd(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{acc_.x + a.x * b.x, acc_.y + a.y * b.y, acc_.z + a.z * b.z, acc_.w + a.w * b.w};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VMSub(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{acc_.x - a.x * b.x, acc_.y - a.y * b.y, acc_.z - a.z * b.z, acc_.w - a.w * b.w};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VAbs(u8 fd, u8 fs, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 r{std::fabs(a.x), std::fabs(a.y), std::fabs(a.z), std::fabs(a.w)};
    SetVf(fd, r, mask);
    UpdateMacFlags(r, mask);
    ++ops_executed_;
}

void VectorUnit::VMin(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), std::min(a.w, b.w)};
    SetVf(fd, r, mask);
    ++ops_executed_;
}

void VectorUnit::VMax(u8 fd, u8 fs, u8 ft, u8 mask) noexcept {
    const Vec4 a = GetVf(fs);
    const Vec4 b = GetVf(ft);
    const Vec4 r{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z), std::max(a.w, b.w)};
    SetVf(fd, r, mask);
    ++ops_executed_;
}

void VectorUnit::VDiv(u8 fs, u8 fsf, u8 ft, u8 ftf) noexcept {
    const float num = SelectLane(GetVf(fs), fsf);
    const float den = SelectLane(GetVf(ft), ftf);
    if (den == 0.0f) {
        status_flags_.div_by_zero = true;
        q_ = std::signbit(num) ? -std::numeric_limits<float>::max()
                               : std::numeric_limits<float>::max();
    } else {
        q_ = num / den;
    }
    ++ops_executed_;
}

void VectorUnit::VSqrt(u8 ft, u8 ftf) noexcept {
    const float v = SelectLane(GetVf(ft), ftf);
    if (v < 0.0f) {
        status_flags_.invalid = true;
        q_ = std::sqrt(-v);
    } else {
        q_ = std::sqrt(v);
    }
    ++ops_executed_;
}

void VectorUnit::VRsqrt(u8 fs, u8 fsf, u8 ft, u8 ftf) noexcept {
    const float num = SelectLane(GetVf(fs), fsf);
    const float den = SelectLane(GetVf(ft), ftf);
    if (den == 0.0f) {
        status_flags_.div_by_zero = true;
        q_ = std::numeric_limits<float>::max();
    } else if (den < 0.0f) {
        status_flags_.invalid = true;
        q_ = num / std::sqrt(-den);
    } else {
        q_ = num / std::sqrt(den);
    }
    ++ops_executed_;
}

void VectorUnit::VClipW(u8 fs, u8 ft) noexcept {
    const Vec4 v = GetVf(fs);
    const float w = std::fabs(GetVf(ft).w);
    u32 bits = 0;
    if (v.x > w)  bits |= 0x01u;
    if (v.x < -w) bits |= 0x02u;
    if (v.y > w)  bits |= 0x04u;
    if (v.y < -w) bits |= 0x08u;
    if (v.z > w)  bits |= 0x10u;
    if (v.z < -w) bits |= 0x20u;
    clip_flags_ = ((clip_flags_ << 6) | bits) & 0xFFFFFFu;
    ++ops_executed_;
}

bool VectorUnit::ExecuteMicroStep() noexcept {
    if (micro_pc_ + 8 > micro_mem_.size()) {
        status_flags_.running = false;
        return false;
    }
    const u32 lower = ReadMicro32(micro_pc_);
    const u32 upper = ReadMicro32(micro_pc_ + 4);
    micro_pc_ += 8;

    const bool e_bit = ((upper >> 30) & 1u) != 0;
    const u8 dest = static_cast<u8>((upper >> 21) & 0xFu);
    const u8 ft = static_cast<u8>((upper >> 16) & 0x1Fu);
    const u8 fs = static_cast<u8>((upper >> 11) & 0x1Fu);
    const u8 fd = static_cast<u8>((upper >> 6) & 0x1Fu);
    const u8 op = static_cast<u8>(upper & 0x3Fu);

    // Core VU upper FMAC opcodes
    switch (op) {
        case 0x28: VAdd(fd, fs, ft, dest); break;
        case 0x2C: VSub(fd, fs, ft, dest); break;
        case 0x2A: VMul(fd, fs, ft, dest); break;
        case 0x29: VMAdd(fd, fs, ft, dest); break;
        case 0x2D: VMSub(fd, fs, ft, dest); break;
        case 0x2B: VMax(fd, fs, ft, dest); break;
        case 0x2F: VMin(fd, fs, ft, dest); break;
        default:   break;  // NOP / unhandled upper op
    }

    // Minimal lower-pipe NOP check (0x8000033C is standard VU NOP)
    (void)lower;

    if (e_bit) {
        status_flags_.running = false;
        return false;
    }
    status_flags_.running = true;
    return true;
}

std::size_t VectorUnit::RunMicroProgram(u32 start_byte_offset, std::size_t max_steps) noexcept {
    micro_pc_ = start_byte_offset;
    status_flags_.running = true;
    std::size_t steps = 0;
    while (steps < max_steps) {
        ++steps;
        if (!ExecuteMicroStep()) {
            break;
        }
    }
    return steps;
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
