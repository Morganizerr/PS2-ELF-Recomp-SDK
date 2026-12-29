#pragma once

#include "ps2sdk/result.hpp"
#include "ps2sdk/types.hpp"

#include <filesystem>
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
};

// Classify a binary buffer using magic signatures rather than assuming
// every .bin file is a PS2 ELF executable.
inline BinaryFileKind ClassifyBinaryFile(std::span<const u8> data) noexcept {
    if (data.size() >= 4 &&
        data[0] == 0x7F && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') {
        return BinaryFileKind::Elf32;
    }

    // ISO9660 Primary Volume Descriptor magic "CD001" at sector 16 (0x8000 + 1)
    constexpr std::size_t kIsoPvdMagicOffset = 0x8001;
    if (data.size() >= kIsoPvdMagicOffset + 5 &&
        data[kIsoPvdMagicOffset + 0] == 'C' &&
        data[kIsoPvdMagicOffset + 1] == 'D' &&
        data[kIsoPvdMagicOffset + 2] == '0' &&
        data[kIsoPvdMagicOffset + 3] == '0' &&
        data[kIsoPvdMagicOffset + 4] == '1') {
        return BinaryFileKind::Iso9660;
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
