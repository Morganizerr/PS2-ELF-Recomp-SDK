#pragma once

#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/ir/ir.hpp"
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
    elf::CodeConfidence confidence = elf::CodeConfidence::UnknownRegion;
    std::string source_region;
    std::string function_name;
    std::size_t count = 1;
    // True when the containing basic block is reachable from this function's
    // entry through statically known CFG edges. False is not proof of data.
    bool reachable_from_function_entry = false;
    // Heuristic only: suspicious byte patterns may be embedded tables/strings
    // located inside executable sections. They remain unsupported until proven otherwise.
    bool suspected_embedded_data = false;
    std::string data_heuristic_reason;
};

struct RecompileOptions {
    ir::OptLevel opt_level = ir::OptLevel::O1;
    bool emit_ir_comments = false;
};

struct ExcludedDataFunctionRecord {
    GuestAddress start_pc = 0;
    GuestAddress end_pc = 0;
    std::string reason;
};

struct RecompileOutput {
    std::string cpp_source;
    std::size_t function_count = 0;
    std::size_t functions_analyzed = 0;
    // Candidate function-start provenance counters; overlapping categories are intentional.
    std::size_t function_starts_from_entry_point = 0;
    std::size_t function_starts_from_region_start = 0;
    std::size_t function_starts_from_direct_call = 0;
    std::size_t function_starts_from_post_return_heuristic = 0;
    std::size_t function_starts_from_symbol = 0;
    std::size_t excluded_data_function_count = 0;
    std::vector<ExcludedDataFunctionRecord> excluded_data_functions;
    std::size_t translated_instructions = 0;
    std::size_t unsupported_instructions = 0;
    std::size_t confirmed_unsupported = 0;
    std::size_t probable_unsupported = 0;
    std::size_t unknown_unsupported = 0;
    std::size_t excluded_data_regions = 0;
    u64 excluded_data_bytes = 0;
    std::size_t ir_instruction_count = 0;
    std::size_t ir_opts_applied = 0;
    ir::IrOptStats ir_opt_stats{};
    std::vector<UnsupportedInstructionRecord> unsupported_report;
};

class StaticRecompiler {
public:
    [[nodiscard]] static Result<RecompileOutput> RecompileBuffer(
        std::span<const u8> elf_bytes,
        const elf::ElfAnalysisResult& analysis,
        RecompileOptions options = {});

    [[nodiscard]] static std::string TranslateInstruction(const mips::DecodedInstruction& d);
};

}  // namespace ps2sdk::recompiler
