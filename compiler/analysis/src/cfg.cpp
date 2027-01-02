#include "ps2sdk/analysis/cfg.hpp"

#include <algorithm>
#include <iomanip>
#include <set>
#include <sstream>
#include <unordered_map>

namespace ps2sdk::analysis {

namespace {

std::string DefaultFuncName(GuestAddress addr) {
    std::ostringstream oss;
    oss << "func_" << std::hex << std::setw(8) << std::setfill('0') << addr;
    return oss.str();
}

void AddUnique(std::vector<GuestAddress>& vec, GuestAddress val) {
    if (std::find(vec.begin(), vec.end(), val) == vec.end()) {
        vec.push_back(val);
    }
}

}  // namespace

const FunctionInfo* AnalysisDatabase::FindFunction(GuestAddress pc) const noexcept {
    for (const auto& fn : functions) {
        if (pc >= fn.start_pc && pc < fn.end_pc) {
            return &fn;
        }
    }
    return nullptr;
}

ControlFlowGraph CfgBuilder::Build(
    GuestAddress entry_pc,
    const std::vector<mips::DecodedInstruction>& instructions) {
    ControlFlowGraph cfg;
    cfg.entry_pc = entry_pc;
    if (instructions.empty()) return cfg;

    // A CFG is only meaningful when instruction addresses are ordered and unique.
    // Keep the input order, but force a block boundary at every discontinuity so
    // bytes from separate executable ranges can never become an implicit edge.
    std::set<GuestAddress> instruction_pcs;
    for (const auto& insn : instructions) instruction_pcs.insert(insn.pc);

    std::set<GuestAddress> leaders;
    leaders.insert(instructions.front().pc);
    if (instruction_pcs.count(entry_pc) != 0) leaders.insert(entry_pc);

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const auto& insn = instructions[i];
        if (i > 0 && instructions[i - 1].pc + 4u != insn.pc) {
            leaders.insert(insn.pc);
        }
        if (!insn.is_branch) continue;

        if (insn.target != 0) leaders.insert(insn.target);
        const std::size_t after_transfer = i + (insn.has_delay_slot ? 2u : 1u);
        if (after_transfer < instructions.size() &&
            (after_transfer == 0 ||
             instructions[after_transfer - 1].pc + 4u == instructions[after_transfer].pc)) {
            leaders.insert(instructions[after_transfer].pc);
        }
    }

    auto close_block = [&](BasicBlock& block, GuestAddress end_pc) {
        if (block.instructions.empty()) return;
        block.end_pc = end_pc;
        cfg.blocks.push_back(std::move(block));
        block = BasicBlock{};
    };

    BasicBlock current;
    bool open = false;
    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const auto& insn = instructions[i];
        if (open && leaders.count(insn.pc) != 0) {
            // A leader reached by ordinary sequential execution has a fallthrough
            // edge only when the guest addresses are contiguous. Never bridge gaps.
            if (current.instructions.back().pc + 4u == insn.pc) {
                AddUnique(current.successors, insn.pc);
            }
            close_block(current, insn.pc);
            open = false;
        }
        if (!open) {
            current.start_pc = insn.pc;
            open = true;
        }
        current.instructions.push_back(insn);

        if (!insn.is_branch) continue;

        const bool has_contiguous_delay_slot = insn.has_delay_slot &&
            i + 1 < instructions.size() && instructions[i].pc + 4u == instructions[i + 1].pc;
        const std::size_t after_transfer = i + (has_contiguous_delay_slot ? 2u : 1u);
        if (has_contiguous_delay_slot) {
            current.instructions.push_back(instructions[i + 1]);
            ++i;
        }

        if (insn.target != 0) AddUnique(current.successors, insn.target);
        const bool has_fallthrough = !insn.is_unconditional_jump || insn.is_call;
        if (has_fallthrough && after_transfer < instructions.size() &&
            instructions[after_transfer - 1].pc + 4u == instructions[after_transfer].pc) {
            AddUnique(current.successors, instructions[after_transfer].pc);
        }

        const GuestAddress end_pc = current.instructions.back().pc + 4u;
        close_block(current, end_pc);
        open = false;
    }

    if (open) close_block(current, current.instructions.back().pc + 4u);

    // Populate predecessor edges only for successors that are actual block starts.
    std::unordered_map<GuestAddress, std::size_t> block_by_pc;
    for (std::size_t i = 0; i < cfg.blocks.size(); ++i) {
        block_by_pc[cfg.blocks[i].start_pc] = i;
    }
    for (const auto& bb : cfg.blocks) {
        for (const GuestAddress succ : bb.successors) {
            const auto it = block_by_pc.find(succ);
            if (it != block_by_pc.end()) {
                AddUnique(cfg.blocks[it->second].predecessors, bb.start_pc);
            }
        }
    }
    return cfg;
}

AnalysisDatabase FunctionAnalyzer::Analyze(
    GuestAddress entry_pc,
    const std::vector<mips::DecodedInstruction>& instructions,
    const std::unordered_map<GuestAddress, std::string>& symbol_hints) {
    AnalysisDatabase db;
    db.entry_pc = entry_pc;
    db.total_instructions = instructions.size();
    db.cfg = CfgBuilder::Build(entry_pc, instructions);
    if (instructions.empty()) {
        return db;
    }

    const GuestAddress min_pc = instructions.front().pc;
    const GuestAddress max_pc = instructions.back().pc + 4;

    // 1. Collect candidate starts while preserving every discovery source.
    // This is diagnostic provenance only: it deliberately does not discard
    // heuristic candidates or claim that a candidate is a proven function.
    std::set<GuestAddress> func_starts;
    std::set<GuestAddress> entry_starts;
    std::set<GuestAddress> region_starts{min_pc};
    std::set<GuestAddress> direct_call_starts;
    std::set<GuestAddress> post_return_starts;
    std::set<GuestAddress> post_return_data_starts;
    if (entry_pc >= min_pc && entry_pc < max_pc) {
        func_starts.insert(entry_pc);
        entry_starts.insert(entry_pc);
    }
    func_starts.insert(min_pc);

    for (const auto& [addr, name] : symbol_hints) {
        (void)name;
        if (addr >= min_pc && addr < max_pc) {
            func_starts.insert(addr);
        }
    }

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const auto& insn = instructions[i];
        if (insn.opcode == mips::Opcode::Jal && insn.target != 0) {
            db.xrefs.push_back({insn.pc, insn.target, XrefKind::DirectCall});
            ++db.direct_calls;
            if (insn.target >= min_pc && insn.target < max_pc) {
                func_starts.insert(insn.target);
                direct_call_starts.insert(insn.target);
            }
        } else if (insn.opcode == mips::Opcode::Jalr) {
            db.xrefs.push_back({insn.pc, 0, XrefKind::IndirectCall});
            ++db.indirect_calls;
        } else if (insn.opcode == mips::Opcode::Jr && insn.is_return) {
            db.xrefs.push_back({insn.pc, 0, XrefKind::Return});
            ++db.returns;
            const std::size_t next_idx = insn.has_delay_slot ? i + 2 : i + 1;
            if (next_idx < instructions.size()) {
                // A return followed by embedded tables/assets is common in stripped
                // PS2 executables. Do not promote every post-return byte sequence to
                // a function: require a short, contiguous, fully decoded prologue.
                // Direct-call targets and ELF symbols remain authoritative and are
                // not subject to this heuristic.
                constexpr std::size_t kPostReturnLookahead = 4;
                std::size_t contiguous_supported = 0;
                bool has_stack_frame_evidence = false;
                GuestAddress expected_pc = instructions[next_idx].pc;
                for (std::size_t look = next_idx;
                     look < instructions.size() && contiguous_supported < kPostReturnLookahead;
                     ++look) {
                    const auto& probe = instructions[look];
                    if (probe.pc != expected_pc || !probe.is_supported) break;
                    ++contiguous_supported;
                    // A common MIPS/R5900 function entry adjusts SP or saves a
                    // callee-saved/link register through SP. This extra evidence
                    // rejects post-return asset/table bytes that happen to decode
                    // as legal instructions. It is intentionally only a heuristic;
                    // direct-call and symbol discoveries are unaffected.
                    const u8 op = probe.primary_opcode;
                    const bool stack_adjust = (op == 0x09u || op == 0x19u) &&
                        probe.rs == 29u && probe.rt == 29u;
                    const bool stack_store = probe.rs == 29u &&
                        (op == 0x28u || op == 0x29u || op == 0x2Bu ||
                         op == 0x3Fu || op == 0x1Fu);
                    has_stack_frame_evidence = has_stack_frame_evidence ||
                        stack_adjust || stack_store;
                    expected_pc += 4u;
                }
                const GuestAddress candidate = instructions[next_idx].pc;
                if (contiguous_supported >= 3) {
                    // Keep a boundary for every candidate so a data tail is not
                    // merged into the preceding function (which can make IR
                    // optimization pathological). Only emit it as code when the
                    // post-return sequence has credible function-frame evidence.
                    func_starts.insert(candidate);
                    post_return_starts.insert(candidate);
                    std::size_t unsupported_lookahead = 0;
                    std::size_t zero_lookahead = 0;
                    for (std::size_t look = next_idx;
                         look < instructions.size() && look < next_idx + 32; ++look) {
                        if (!instructions[look].is_supported) ++unsupported_lookahead;
                        if (instructions[look].raw == 0) ++zero_lookahead;
                    }
                    if (!has_stack_frame_evidence &&
                        (zero_lookahead >= 8 || unsupported_lookahead >= 2)) {
                        post_return_data_starts.insert(candidate);
                    }
                }
            }
        } else if (insn.opcode == mips::Opcode::Jr && !insn.is_return) {
            db.xrefs.push_back({insn.pc, 0, XrefKind::Jump});
        } else if (insn.opcode == mips::Opcode::J && insn.target != 0) {
            db.xrefs.push_back({insn.pc, insn.target, XrefKind::Jump});
        } else if (insn.is_branch && insn.target != 0) {
            db.xrefs.push_back({insn.pc, insn.target, XrefKind::DirectBranch});
        }
    }

    // 2. Materialize sorted function records
    std::vector<GuestAddress> starts(func_starts.begin(), func_starts.end());
    for (std::size_t i = 0; i < starts.size(); ++i) {
        FunctionInfo fn;
        fn.start_pc = starts[i];
        fn.end_pc = (i + 1 < starts.size()) ? starts[i + 1] : max_pc;
        fn.from_entry_point = entry_starts.count(fn.start_pc) != 0;
        fn.from_region_start = region_starts.count(fn.start_pc) != 0;
        fn.from_direct_call = direct_call_starts.count(fn.start_pc) != 0;
        fn.from_post_return_heuristic = post_return_starts.count(fn.start_pc) != 0;
        fn.suspected_embedded_data = post_return_data_starts.count(fn.start_pc) != 0 &&
            (fn.end_pc - fn.start_pc) >= 0x100u;
        const auto sym = symbol_hints.find(fn.start_pc);
        if (sym != symbol_hints.end() && !sym->second.empty()) {
            fn.name = sym->second;
            fn.from_symbol = true;
        } else {
            fn.name = DefaultFuncName(fn.start_pc);
        }
        db.functions.push_back(std::move(fn));
    }

    // 3. Populate per-function stats, callees, callers, jump-table hints, and recursion
    auto find_fn_idx = [&](GuestAddress pc) -> std::size_t {
        for (std::size_t i = 0; i < db.functions.size(); ++i) {
            if (pc >= db.functions[i].start_pc && pc < db.functions[i].end_pc) {
                return i;
            }
        }
        return db.functions.size();
    };

    for (const auto& bb : db.cfg.blocks) {
        const std::size_t idx = find_fn_idx(bb.start_pc);
        if (idx < db.functions.size()) {
            db.functions[idx].block_count += 1;
            db.functions[idx].instruction_count += bb.instructions.size();
        }
    }

    for (const auto& insn : instructions) {
        const std::size_t idx = find_fn_idx(insn.pc);
        if (idx >= db.functions.size()) continue;
        auto& fn = db.functions[idx];

        if (insn.opcode == mips::Opcode::Jalr) {
            fn.has_indirect_call = true;
        } else if (insn.opcode == mips::Opcode::Jr && !insn.is_return) {
            // Non-return jr $reg is a classic switch/jump-table dispatch candidate
            fn.has_jump_table_hint = true;
        } else if (insn.opcode == mips::Opcode::Jal && insn.target != 0) {
            AddUnique(fn.callees, insn.target);
            if (insn.target == fn.start_pc) {
                fn.is_recursive = true;
            }
            const std::size_t callee_idx = find_fn_idx(insn.target);
            if (callee_idx < db.functions.size()) {
                AddUnique(db.functions[callee_idx].callers, fn.start_pc);
            }
        }
    }

    for (const auto& fn : db.functions) {
        if (fn.is_recursive) ++db.recursive_functions;
        if (fn.has_jump_table_hint) ++db.jump_table_hints;
    }

    return db;
}

}  // namespace ps2sdk::analysis
