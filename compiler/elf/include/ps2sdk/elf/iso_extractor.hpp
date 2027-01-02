#pragma once

#include "ps2sdk/result.hpp"
#include "ps2sdk/types.hpp"

#include <filesystem>
#include <array>
#include <utility>
#include <span>
#include <string>
#include <vector>

namespace ps2sdk::elf {

enum class BinaryFileKind {
    Unknown,
    Elf32,
    Iso9660,
    RawData,
};

struct IsoEntry {
    std::string path;
    u64 size_bytes = 0;
    bool is_directory = false;
    // ISO9660 logical block address. Zero for entries from non-ISO extractors.
    u32 extent_lba = 0;
};

// Classify a binary buffer using magic signatures rather than assuming
// every .bin file is a PS2 ELF executable.
inline BinaryFileKind ClassifyBinaryFile(std::span<const u8> data) noexcept {
    if (data.size() >= 4 &&
        data[0] == 0x7F && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') {
        return BinaryFileKind::Elf32;
    }

    // ISO9660 cooked sectors (2048 bytes) and raw CD sectors (2352/2448 bytes).
    // Raw Mode-2/Form-1 user data starts 24 bytes after each sector header.
    constexpr std::size_t kPvdSector = 16;
    constexpr std::array<std::pair<std::size_t, std::size_t>, 5> layouts{{
        {2048, 0}, {2352, 24}, {2352, 16}, {2448, 24}, {2448, 16}
    }};
    for (const auto& [sector_size, user_offset] : layouts) {
        const std::size_t off = kPvdSector * sector_size + user_offset + 1;
        if (data.size() >= off + 5 && data[off] == 'C' && data[off + 1] == 'D' &&
            data[off + 2] == '0' && data[off + 3] == '0' && data[off + 4] == '1') {
            return BinaryFileKind::Iso9660;
        }
    }

    return data.empty() ? BinaryFileKind::Unknown : BinaryFileKind::RawData;
}

inline std::string_view BinaryFileKindToString(BinaryFileKind kind) noexcept {
    switch (kind) {
        case BinaryFileKind::Elf32:   return "ELF32";
        case BinaryFileKind::Iso9660: return "ISO9660";
        case BinaryFileKind::RawData: return "RAW_DATA";
        case BinaryFileKind::Unknown: return "UNKNOWN";
    }
    return "UNKNOWN";
}

// Extensible ISO filesystem extraction interface (full ISO9660 reader scheduled for M5/CDVD).
class IIsoExtractor {
public:
    virtual ~IIsoExtractor() = default;

    [[nodiscard]] virtual Result<std::vector<IsoEntry>> ListEntries(
        const std::filesystem::path& iso_path) const = 0;

    [[nodiscard]] virtual Result<std::vector<u8>> ExtractFile(
        const std::filesystem::path& iso_path,
        const std::string& entry_path) const = 0;
};

}  // namespace ps2sdk::elf
