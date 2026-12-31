#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace ps2sdk {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

using GuestAddress = u32;
using FileOffset = u64;

constexpr bool IsAligned(u64 value, u64 alignment) noexcept {
    return alignment != 0 && (value % alignment) == 0;
}

inline bool ReadLe16(std::span<const u8> data, std::size_t offset, u16& out) noexcept {
    if (offset > data.size() || data.size() - offset < sizeof(u16)) {
        return false;
    }
    out = static_cast<u16>(data[offset]) |
          static_cast<u16>(static_cast<u16>(data[offset + 1]) << 8);
    return true;
}

inline bool ReadLe32(std::span<const u8> data, std::size_t offset, u32& out) noexcept {
    if (offset > data.size() || data.size() - offset < sizeof(u32)) {
        return false;
    }
    out = static_cast<u32>(data[offset]) |
          (static_cast<u32>(data[offset + 1]) << 8) |
          (static_cast<u32>(data[offset + 2]) << 16) |
          (static_cast<u32>(data[offset + 3]) << 24);
    return true;
}

inline bool ReadBe32(std::span<const u8> data, std::size_t offset, u32& out) noexcept {
    if (offset > data.size() || data.size() - offset < sizeof(u32)) {
        return false;
    }
    out = (static_cast<u32>(data[offset]) << 24) |
          (static_cast<u32>(data[offset + 1]) << 16) |
          (static_cast<u32>(data[offset + 2]) << 8) |
          static_cast<u32>(data[offset + 3]);
    return true;
}

}  // namespace ps2sdk
