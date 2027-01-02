#pragma once

#include "ps2sdk/mips/r5900_types.hpp"
#include "ps2sdk/types.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace ps2sdk::analysis {

struct BasicBlock {
    GuestAddress start_pc = 0;
    GuestAddress end_pc = 0;  // exclusive
    std::vector<mips::DecodedInstruction> instructions;
    std::vector<GuestAddress> successors;
    std::vector<GuestAddress> predecessors;
};

struct ControlFlowGraph {
    GuestAddress entry_pc = 0;
    std::vector<BasicBlock> blocks;
};

enum class XrefKind : u8 {
    DirectBranch = 0,
    DirectCall = 1,
    IndirectCall = 2,
    Jump = 3,
    Return = 4,
};

struct CrossReference {
    GuestAddress from_pc = 0;
    GuestAddress to_pc = 0;  // 0 for indirect/return
    XrefKind kind = XrefKind::DirectBranch;
};

struct FunctionInfo {
    GuestAddress start_pc = 0;
    GuestAddress end_pc = 0;  // exclusive
    std::string name;
    bool from_symbol = false;
    // Candidate-start provenance. Multiple sources may identify the same address.
    bool from_entry_point = false;
    bool from_region_start = false;
    bool from_direct_call = false;
    bool from_post_return_heuristic = false;
    // Post-return candidates with strong padding/asset evidence are retained as
    // boundaries but excluded from code emission by the recompiler.
    bool suspected_embedded_data = false;
    bool is_recursive = false;
    bool has_indirect_call = false;
    bool has_jump_table_hint = false;
    std::size_t instruction_count = 0;
    std::size_t block_count = 0;
    std::vector<GuestAddress> callees;
    std::vector<GuestAddress> callers;
};

struct AnalysisDatabase {
    GuestAddress entry_pc = 0;
    ControlFlowGraph cfg;
    std::vector<FunctionInfo> functions;
    std::vector<CrossReference> xrefs;
    std::size_t total_instructions = 0;
    std::size_t direct_calls = 0;
    std::size_t indirect_calls = 0;
    std::size_t returns = 0;
    std::size_t recursive_functions = 0;
    std::size_t jump_table_hints = 0;

    [[nodiscard]] const FunctionInfo* FindFunction(GuestAddress pc) const noexcept;
};

class CfgBuilder {
public:
    [[nodiscard]] static ControlFlowGraph Build(
        GuestAddress entry_pc,
        const std::vector<mips::DecodedInstruction>& instructions);
};

class FunctionAnalyzer {
public:
    [[nodiscard]] static AnalysisDatabase Analyze(
        GuestAddress entry_pc,
        const std::vector<mips::DecodedInstruction>& instructions,
        const std::unordered_map<GuestAddress, std::string>& symbol_hints = {});
};

}  // namespace ps2sdk::analysis
