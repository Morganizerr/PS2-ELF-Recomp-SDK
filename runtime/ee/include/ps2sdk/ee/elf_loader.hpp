#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/result.hpp"

#include <limits>
#include <span>

namespace ps2sdk::ee {

// Loads every PT_LOAD segment into EE memory, copies file-backed bytes, and
// clears the zero-fill tail (BSS). Returns the ELF entry point on success.
// This helper intentionally does not load IOP modules or initialize PS2 devices.
[[nodiscard]] inline Result<GuestAddress> LoadElfImage(
    EeRuntime& runtime,
    std::span<const u8> elf_bytes,
    const elf::ElfAnalysisResult& analysis) {
    if (!analysis.valid_ps2_elf) {
        return Result<GuestAddress>::Err(ErrorCode::ValidationFailed,
            "Cannot load an invalid PS2 ELF", analysis.source_path);
    }
    bool found_loadable = false;
    bool entry_in_executable_segment = false;
    for (const auto& segment : analysis.segments) {
        if (!segment.IsLoadable()) continue;
        found_loadable = true;
        if (segment.memsz < segment.filesz) {
            return Result<GuestAddress>::Err(ErrorCode::InvalidFormat,
                "ELF PT_LOAD memsz is smaller than filesz", analysis.source_path);
        }
        const std::uint64_t file_end = static_cast<std::uint64_t>(segment.offset) + segment.filesz;
        if (file_end > elf_bytes.size()) {
            return Result<GuestAddress>::Err(ErrorCode::OutOfBounds,
                "ELF PT_LOAD file range exceeds input bytes", analysis.source_path);
        }
        const std::uint64_t mem_end = static_cast<std::uint64_t>(segment.vaddr) + segment.memsz;
        if (mem_end > static_cast<std::uint64_t>(std::numeric_limits<GuestAddress>::max()) + 1u) {
            return Result<GuestAddress>::Err(ErrorCode::OutOfBounds,
                "ELF PT_LOAD virtual address range overflows", analysis.source_path);
        }
        if (segment.IsExecutable() && analysis.header.entry >= segment.vaddr &&
            static_cast<std::uint64_t>(analysis.header.entry) < mem_end) {
            entry_in_executable_segment = true;
        }
    }
    if (!found_loadable) {
        return Result<GuestAddress>::Err(ErrorCode::InvalidFormat,
            "ELF contains no loadable PT_LOAD segments", analysis.source_path);
    }
    if (!entry_in_executable_segment) {
        return Result<GuestAddress>::Err(ErrorCode::ValidationFailed,
            "ELF entry point is not inside an executable PT_LOAD segment", analysis.source_path);
    }

    // Validation is complete; only now mutate EE memory so malformed input
    // cannot leave a half-loaded image behind.
    for (const auto& segment : analysis.segments) {
        if (!segment.IsLoadable()) continue;
        if (segment.filesz != 0 &&
            !runtime.LoadBuffer(segment.vaddr, elf_bytes.data() + segment.offset, segment.filesz)) {
            return Result<GuestAddress>::Err(ErrorCode::OutOfBounds,
                "ELF PT_LOAD file data does not fit EE memory", analysis.source_path);
        }
        const std::size_t zero_bytes = static_cast<std::size_t>(segment.memsz - segment.filesz);
        const std::uint64_t zero_start = static_cast<std::uint64_t>(segment.vaddr) + segment.filesz;
        if (zero_bytes != 0 && zero_start > std::numeric_limits<GuestAddress>::max()) {
            return Result<GuestAddress>::Err(ErrorCode::OutOfBounds,
                "ELF PT_LOAD zero-fill address overflows", analysis.source_path);
        }
        if (zero_bytes != 0 &&
            !runtime.ClearBuffer(static_cast<GuestAddress>(zero_start), zero_bytes)) {
            return Result<GuestAddress>::Err(ErrorCode::OutOfBounds,
                "ELF PT_LOAD zero-fill tail does not fit EE memory", analysis.source_path);
        }
    }
    return analysis.header.entry;
}

}  // namespace ps2sdk::ee
