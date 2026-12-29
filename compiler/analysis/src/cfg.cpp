#include "ps2sdk/analysis/cfg.hpp"

#include <algorithm>
#include <set>

namespace ps2sdk::analysis {

ControlFlowGraph CfgBuilder::Build(
    GuestAddress entry_pc,
    const std::vector<mips::DecodedInstruction>& instructions) {
    ControlFlowGraph cfg;
    cfg.entry_pc = entry_pc;
    if (instructions.empty()) {
        return cfg;
    }

    std::set<GuestAddress> leaders;
    leaders.insert(instructions.front().pc);

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const auto& insn = instructions[i];
        if (insn.is_branch) {
            if (insn.target != 0) {
                leaders.insert(insn.target);
            }
            const std::size_t next_idx = insn.has_delay_slot ? i + 2 : i + 1;
            if (next_idx < instructions.size()) {
                leaders.insert(instructions[next_idx].pc);
            }
        }
    }

    BasicBlock current;
    bool open = false;

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const auto& insn = instructions[i];
        if (open && leaders.count(insn.pc) > 0) {
            current.end_pc = insn.pc;
            cfg.blocks.push_back(std::move(current));
            current = BasicBlock{};
            open = false;
        }
        if (!open) {
            current.start_pc = insn.pc;
            open = true;
        }
        current.instructions.push_back(insn);

        // Close after delay slot if branch has one
        if (insn.is_branch && !insn.has_delay_slot) {
            if (insn.target != 0) current.successors.push_back(insn.target);
            if (!insn.is_unconditional_jump && i + 1 < instructions.size()) {
                current.successors.push_back(instructions[i + 1].pc);
            }
            current.end_pc = insn.pc + 4;
            cfg.blocks.push_back(std::move(current));
            current = BasicBlock{};
            open = false;
        } else if (i > 0 && instructions[i - 1].is_branch && instructions[i - 1].has_delay_slot) {
            const auto& br = instructions[i - 1];
            if (br.target != 0) current.successors.push_back(br.target);
            if (!br.is_unconditional_jump && !br.is_call && i + 1 < instructions.size()) {
                current.successors.push_back(instructions[i + 1].pc);
            }
            current.end_pc = insn.pc + 4;
            cfg.blocks.push_back(std::move(current));
            current = BasicBlock{};
            open = false;
        }
    }

    if (open) {
        current.end_pc = current.instructions.back().pc + 4;
        cfg.blocks.push_back(std::move(current));
    }

    return cfg;
}

}  // namespace ps2sdk::analysis
