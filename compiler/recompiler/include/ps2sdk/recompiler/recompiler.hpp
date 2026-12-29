#pragma once

#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/mips/r5900_types.hpp"
#include "ps2sdk/result.hpp"

#include <string>
#include <vector>

namespace ps2sdk::recompiler {

struct UnsupportedInstructionRecord {
    GuestAddress pc = 0;
    u32 raw = 0;
    u8 primary_opcode = 0;
    std::string category;
    std::string reason;
};

struct RecompileOutput {
    std::string cpp_source;
    std::size_t function_count = 0;
    std::size_t translated_instructions = 0;
    std::size_t unsupported_instructions = 0;
    std::vector<UnsupportedInstructionRecord> unsupported_report;
};

class StaticRecompiler {
public:
    [[nodiscard]] static Result<RecompileOutput> RecompileBuffer(
        std::span<const u8> elf_bytes,
        const elf::ElfAnalysisResult& analysis);

    [[nodiscard]] static std::string TranslateInstruction(const mips::DecodedInstruction& d);
};

}  // namespace ps2sdk::recompiler
