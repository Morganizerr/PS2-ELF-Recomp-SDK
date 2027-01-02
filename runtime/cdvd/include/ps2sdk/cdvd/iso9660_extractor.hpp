#pragma once

#include "ps2sdk/elf/iso_extractor.hpp"

#include <optional>
#include <string>

namespace ps2sdk::cdvd {

struct SystemCnfInfo {
    std::string boot2_raw;
    std::string boot2_path;  // Normalized ISO path, e.g. "SLUS_203.12"
    std::string vmode;
    std::string version;
};

class Iso9660Extractor final : public elf::IIsoExtractor {
public:
    [[nodiscard]] Result<std::vector<elf::IsoEntry>> ListEntries(
        const std::filesystem::path& iso_path) const override;

    [[nodiscard]] Result<std::vector<u8>> ExtractFile(
        const std::filesystem::path& iso_path,
        const std::string& entry_path) const override;

    // Read a bounded range from a previously indexed ISO entry without walking
    // the ISO directory tree again. This keeps repeated IOP FILEIO reads cheap.
    [[nodiscard]] Result<std::vector<u8>> ExtractFileRange(
        const std::filesystem::path& iso_path,
        const elf::IsoEntry& entry,
        u64 offset,
        std::size_t length) const;

    // Parses PS2 SYSTEM.CNF text content and extracts BOOT2/VMODE/VER fields.
    [[nodiscard]] static SystemCnfInfo ParseSystemCnf(std::string_view content);

    // Convenience helper: locates SYSTEM.CNF inside an ISO and parses it.
    [[nodiscard]] Result<SystemCnfInfo> ReadSystemCnf(
        const std::filesystem::path& iso_path) const;
};

}  // namespace ps2sdk::cdvd
