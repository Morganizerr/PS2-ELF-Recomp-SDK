#pragma once

#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/ee/elf_loader.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace ps2sdk::cdvd {

struct DiscBootResult {
    SystemCnfInfo system_cnf;
    std::string boot2_path;
    GuestAddress entry_point = 0;
    std::size_t boot_elf_size = 0;
};

// Resolve SYSTEM.CNF -> BOOT2, extract the ELF and load its PT_LOAD segments
// into EE memory. This is a disc boot-image loader, not a PS2 BIOS/CDVD runtime.
[[nodiscard]] inline Result<DiscBootResult> LoadBootElfFromDisc(
    ee::EeRuntime& runtime, const std::filesystem::path& disc_path) {
    Iso9660Extractor extractor;
    auto system_cnf = extractor.ReadSystemCnf(disc_path);
    if (!system_cnf.Ok()) {
        return Result<DiscBootResult>::Err(system_cnf.GetError().code,
            "SYSTEM.CNF read failed: " + system_cnf.GetError().message, disc_path.string());
    }
    if (system_cnf.Value().boot2_path.empty()) {
        return Result<DiscBootResult>::Err(ErrorCode::InvalidFormat,
            "SYSTEM.CNF has no usable BOOT2 path", disc_path.string());
    }

    auto boot_elf = extractor.ExtractFile(disc_path, system_cnf.Value().boot2_path);
    if (!boot_elf.Ok()) {
        return Result<DiscBootResult>::Err(boot_elf.GetError().code,
            "BOOT2 extraction failed: " + boot_elf.GetError().message, disc_path.string());
    }
    if (boot_elf.Value().empty()) {
        return Result<DiscBootResult>::Err(ErrorCode::InvalidFormat,
            "BOOT2 file is empty", disc_path.string());
    }

    auto analysis = elf::ElfAnalyzer::AnalyzeBuffer(boot_elf.Value(), system_cnf.Value().boot2_path);
    if (!analysis.Ok()) {
        return Result<DiscBootResult>::Err(analysis.GetError().code,
            "BOOT2 ELF analysis failed: " + analysis.GetError().message, disc_path.string());
    }
    auto loaded = ee::LoadElfImage(runtime, boot_elf.Value(), analysis.Value());
    if (!loaded.Ok()) {
        return Result<DiscBootResult>::Err(loaded.GetError().code,
            "BOOT2 ELF load failed: " + loaded.GetError().message, disc_path.string());
    }

    DiscBootResult result;
    result.system_cnf = system_cnf.Value();
    result.boot2_path = system_cnf.Value().boot2_path;
    result.entry_point = loaded.Value();
    result.boot_elf_size = boot_elf.Value().size();
    return result;
}

}  // namespace ps2sdk::cdvd
