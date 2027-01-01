#pragma once

#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <cstdint>
#include <queue>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace ps2sdk::analysis {

struct ReachabilityResult {
    std::unordered_set<GuestAddress> reachable_pcs;
    std::unordered_map<GuestAddress, u32> insn_map;
    std::size_t entry_seeds = 0;
    std::size_t prologue_seeds = 0;
    std::size_t jal_seeds = 0;
    std::size_t delay_slots_marked = 0;
    std::size_t unresolved_indirect_calls = 0;
    std::size_t unresolved_indirect_jumps = 0;
    std::size_t unmapped_control_targets = 0;

    [[nodiscard]] bool IsReachable(GuestAddress pc) const {
        return reachable_pcs.find(pc) != reachable_pcs.end();
    }

    [[nodiscard]] std::size_t TotalSeeds() const {
        return entry_seeds + prologue_seeds + jal_seeds;
    }
};

class ReachabilityAnalyzer {
public:
    [[nodiscard]] static ReachabilityResult Analyze(
        std::span<const u8> elf_bytes,
        const elf::ElfAnalysisResult& analysis) {
        ReachabilityResult res;

        // 1. Build fast PC -> raw word lookup across all executable regions
        for (const auto& reg : analysis.executable_regions) {
            const auto insns = elf::ElfAnalyzer::ExtractInstructions(elf_bytes, reg);
            if (!insns.Ok()) continue;
            for (const auto& iw : insns.Value()) {
                res.insn_map[iw.vaddr] = iw.raw;
            }
        }
        if (res.insn_map.empty()) return res;

        std::queue<GuestAddress> worklist;
        auto push_seed = [&](GuestAddress pc) {
            if (res.insn_map.find(pc) != res.insn_map.end() &&
                res.reachable_pcs.find(pc) == res.reachable_pcs.end()) {
                worklist.push(pc);
            }
        };
        auto push_control_target = [&](GuestAddress pc) {
            if (res.insn_map.find(pc) == res.insn_map.end()) {
                ++res.unmapped_control_targets;
                return;
            }
            push_seed(pc);
        };

        // 2. Seed from ELF entry point
        if (res.insn_map.find(analysis.header.entry) != res.insn_map.end()) {
            push_seed(analysis.header.entry);
            res.entry_seeds = 1;
        }

        // 3. Seed from common R5900 function prologues (addiu $sp, $sp, -N, 16-byte aligned)
        //    and direct JAL targets that land inside executable regions.
        std::unordered_set<GuestAddress> seen_jal;
        for (const auto& [pc, raw] : res.insn_map) {
            const u32 op = (raw >> 26) & 0x3Fu;
            if (op == 0x09u) {  // ADDIU
                const u32 rs = (raw >> 21) & 0x1Fu;
                const u32 rt = (raw >> 16) & 0x1Fu;
                const i16 imm = static_cast<i16>(raw & 0xFFFFu);
                if (rs == 29u && rt == 29u && imm < 0 && ((-static_cast<i32>(imm)) % 16 == 0)) {
                    push_seed(pc);
                    ++res.prologue_seeds;
                }
            } else if (op == 0x03u) {  // JAL
                const GuestAddress target = ((pc + 4u) & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2);
                if (res.insn_map.find(target) != res.insn_map.end() && seen_jal.insert(target).second) {
                    push_seed(target);
                    ++res.jal_seeds;
                }
            }
        }

        // 4. Worklist BFS through straight-line code, delay slots, branches, and jumps
        constexpr std::size_t kMaxVisitGuard = 2u * 1024u * 1024u;
        std::size_t visited = 0;

        auto mark_delay_slot = [&](GuestAddress delay_pc) {
            if (res.insn_map.find(delay_pc) != res.insn_map.end()) {
                if (res.reachable_pcs.insert(delay_pc).second) {
                    ++res.delay_slots_marked;
                }
            }
        };

        while (!worklist.empty() && visited < kMaxVisitGuard) {
            const GuestAddress pc = worklist.front();
            worklist.pop();
            if (!res.reachable_pcs.insert(pc).second) continue;
            ++visited;

            const auto it = res.insn_map.find(pc);
            if (it == res.insn_map.end()) continue;
            const u32 raw = it->second;
            const u32 op = (raw >> 26) & 0x3Fu;
            const u32 rs = (raw >> 21) & 0x1Fu;
            const u32 rt = (raw >> 16) & 0x1Fu;
            const u32 funct = raw & 0x3Fu;
            const i32 imm_sext = static_cast<i16>(raw & 0xFFFFu);

            if (op == 0x02u) {  // J
                mark_delay_slot(pc + 4u);
                const GuestAddress target = ((pc + 4u) & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2);
                push_control_target(target);
                continue;
            }
            if (op == 0x03u) {  // JAL
                mark_delay_slot(pc + 4u);
                const GuestAddress target = ((pc + 4u) & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2);
                push_control_target(target);
                push_seed(pc + 8u);
                continue;
            }
            if (op == 0x00u && (funct == 0x08u || funct == 0x09u)) {  // JR / JALR
                mark_delay_slot(pc + 4u);
                if (funct == 0x09u) {
                    ++res.unresolved_indirect_calls;
                    push_seed(pc + 8u);  // JALR returns here after the callee
                } else if (rs == 31u) {
                    // Conventional function return: target is supplied by $ra.
                } else {
                    ++res.unresolved_indirect_jumps;
                }
                continue;
            }
            // ERET transfers to EPC; the dynamic target cannot be resolved statically.
            if (raw == 0x42000018u) {
                ++res.unresolved_indirect_jumps;
                continue;
            }
            // BEQ / BNE / BLEZ / BGTZ / BEQL / BNEL / BLEZL / BGTZL
            if (op == 0x04u || op == 0x05u || op == 0x06u || op == 0x07u ||
                op == 0x14u || op == 0x15u || op == 0x16u || op == 0x17u) {
                mark_delay_slot(pc + 4u);
                const GuestAddress target = static_cast<GuestAddress>(
                    static_cast<i64>(pc + 4u) + (static_cast<i64>(imm_sext) * 4));
                push_control_target(target);
                // Unconditional branch idiom: beq $zero, $zero, target
                if (!(op == 0x04u && rs == 0u && rt == 0u)) {
                    push_seed(pc + 8u);
                }
                continue;
            }
            // REGIMM branches: BLTZ, BGEZ, BLTZL, BGEZL, BLTZAL, BGEZAL, BLTZALL, BGEZALL
            if (op == 0x01u && (rt == 0x00u || rt == 0x01u || rt == 0x02u || rt == 0x03u ||
                                rt == 0x10u || rt == 0x11u || rt == 0x12u || rt == 0x13u)) {
                mark_delay_slot(pc + 4u);
                const GuestAddress target = static_cast<GuestAddress>(
                    static_cast<i64>(pc + 4u) + (static_cast<i64>(imm_sext) * 4));
                push_control_target(target);
                push_seed(pc + 8u);
                continue;
            }
            // COP1 BC1F/BC1T/BC1FL/BC1TL & COP2 BC2F/BC2T
            if ((op == 0x11u || op == 0x12u) && rs == 0x08u) {
                mark_delay_slot(pc + 4u);
                const GuestAddress target = static_cast<GuestAddress>(
                    static_cast<i64>(pc + 4u) + (static_cast<i64>(imm_sext) * 4));
                push_control_target(target);
                push_seed(pc + 8u);
                continue;
            }

            // Straight-line fallthrough
            push_seed(pc + 4u);
        }

        return res;
    }
};

}  // namespace ps2sdk::analysis
