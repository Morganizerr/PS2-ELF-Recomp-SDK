#include "ps2sdk/ir/ir.hpp"

#include <array>

namespace ps2sdk::ir {

namespace {

bool IsPureAluWrite(mips::Opcode op) noexcept {
    switch (op) {
        case mips::Opcode::Add:
        case mips::Opcode::Addu:
        case mips::Opcode::Sub:
        case mips::Opcode::Subu:
        case mips::Opcode::Addi:
        case mips::Opcode::Addiu:
        case mips::Opcode::Daddiu:
        case mips::Opcode::And:
        case mips::Opcode::Andi:
        case mips::Opcode::Or:
        case mips::Opcode::Ori:
        case mips::Opcode::Xor:
        case mips::Opcode::Xori:
        case mips::Opcode::Nor:
        case mips::Opcode::Lui:
        case mips::Opcode::Sll:
        case mips::Opcode::Srl:
        case mips::Opcode::Sra:
        case mips::Opcode::Slt:
        case mips::Opcode::Sltu:
        case mips::Opcode::Slti:
        case mips::Opcode::Sltiu:
            return true;
        default:
            return false;
    }
}

u8 GetDstGpr(const mips::DecodedInstruction& d, bool& writes) noexcept {
    writes = false;
    switch (d.opcode) {
        case mips::Opcode::Add:
        case mips::Opcode::Addu:
        case mips::Opcode::Sub:
        case mips::Opcode::Subu:
        case mips::Opcode::Dadd:
        case mips::Opcode::Daddu:
        case mips::Opcode::Dsub:
        case mips::Opcode::Dsubu:
        case mips::Opcode::And:
        case mips::Opcode::Or:
        case mips::Opcode::Xor:
        case mips::Opcode::Nor:
        case mips::Opcode::Sll:
        case mips::Opcode::Srl:
        case mips::Opcode::Sra:
        case mips::Opcode::Sllv:
        case mips::Opcode::Srlv:
        case mips::Opcode::Srav:
        case mips::Opcode::Dsll:
        case mips::Opcode::Dsrl:
        case mips::Opcode::Dsra:
        case mips::Opcode::Dsll32:
        case mips::Opcode::Dsrl32:
        case mips::Opcode::Dsra32:
        case mips::Opcode::Dsllv:
        case mips::Opcode::Dsrlv:
        case mips::Opcode::Dsrav:
        case mips::Opcode::Slt:
        case mips::Opcode::Sltu:
        case mips::Opcode::Mfhi:
        case mips::Opcode::Mflo:
        case mips::Opcode::Mfhi1:
        case mips::Opcode::Mflo1:
            writes = true;
            return d.rd;
        case mips::Opcode::Addi:
        case mips::Opcode::Addiu:
        case mips::Opcode::Slti:
        case mips::Opcode::Sltiu:
        case mips::Opcode::Andi:
        case mips::Opcode::Ori:
        case mips::Opcode::Xori:
        case mips::Opcode::Lui:
        case mips::Opcode::Lb:
        case mips::Opcode::Lbu:
        case mips::Opcode::Lh:
        case mips::Opcode::Lhu:
        case mips::Opcode::Lw:
        case mips::Opcode::Lwu:
        case mips::Opcode::Ld:
        case mips::Opcode::Ldl:
        case mips::Opcode::Ldr:
        case mips::Opcode::Lq:
        case mips::Opcode::Mfc0:
        case mips::Opcode::Cfc1:
            writes = true;
            return d.rt;
        default:
            return 0;
    }
}

IrOp ClassifyOp(const mips::DecodedInstruction& d) noexcept {
    if (d.opcode == mips::Opcode::Nop || d.opcode == mips::Opcode::Sync) return IrOp::Nop;
    if (d.opcode == mips::Opcode::Jr && d.is_return) return IrOp::Return;
    if (d.is_call) return IrOp::Call;
    if (d.is_branch) return IrOp::Branch;
    switch (d.opcode) {
        case mips::Opcode::Sb:
        case mips::Opcode::Sh:
        case mips::Opcode::Sw:
        case mips::Opcode::Sd:
        case mips::Opcode::Sq:
        case mips::Opcode::Sqc2:
        case mips::Opcode::Swl:
        case mips::Opcode::Swr:
        case mips::Opcode::Sdl:
        case mips::Opcode::Sdr:
        case mips::Opcode::Swc1:
            return IrOp::Store;
        case mips::Opcode::Lb:
        case mips::Opcode::Lbu:
        case mips::Opcode::Lh:
        case mips::Opcode::Lhu:
        case mips::Opcode::Lw:
        case mips::Opcode::Lwu:
        case mips::Opcode::Ld:
        case mips::Opcode::Ldl:
        case mips::Opcode::Ldr:
        case mips::Opcode::Lq:
        case mips::Opcode::Lwl:
        case mips::Opcode::Lwr:
        case mips::Opcode::Lwc1:
        case mips::Opcode::Lqc2:
            return IrOp::Load;
        default:
            break;
    }
    switch (d.category) {
        case mips::InstructionCategory::Cop1:
            return IrOp::Fpu;
        case mips::InstructionCategory::Mmi:
            return IrOp::Mmi;
        case mips::InstructionCategory::Cop0:
        case mips::InstructionCategory::Special:
            if (d.opcode == mips::Opcode::Syscall || d.opcode == mips::Opcode::Break ||
                d.opcode == mips::Opcode::Ei || d.opcode == mips::Opcode::Di ||
                d.opcode == mips::Opcode::Eret) {
                return IrOp::System;
            }
            break;
        default:
            break;
    }
    if (!d.is_supported) return IrOp::Fallback;
    if (d.opcode == mips::Opcode::Lui) return IrOp::Const32;
    if (IsPureAluWrite(d.opcode)) return IrOp::Alu;
    return IrOp::Alu;
}

bool IsRedundantSelfMove(const mips::DecodedInstruction& d) noexcept {
    if (d.opcode == mips::Opcode::Addu || d.opcode == mips::Opcode::Or ||
        d.opcode == mips::Opcode::Daddu || d.opcode == mips::Opcode::Xor) {
        if (d.rd != 0 && d.rd == d.rs && d.rt == 0) return true;
        if (d.rd != 0 && d.rd == d.rt && d.rs == 0 && d.opcode != mips::Opcode::Xor) return true;
    }
    if (d.opcode == mips::Opcode::Addiu || d.opcode == mips::Opcode::Ori ||
        d.opcode == mips::Opcode::Xori) {
        if (d.rt != 0 && d.rt == d.rs && d.uimm == 0) return true;
    }
    if (d.opcode == mips::Opcode::Sll || d.opcode == mips::Opcode::Srl) {
        if (d.rd != 0 && d.rd == d.rt && d.sa == 0) return true;
    }
    return false;
}

}  // namespace

std::size_t IrModule::TotalInstructions() const noexcept {
    std::size_t total = 0;
    for (const auto& fn : functions) {
        for (const auto& bb : fn.blocks) {
            total += bb.instrs.size();
        }
    }
    return total;
}

std::size_t IrModule::LiveInstructions() const noexcept {
    std::size_t live = 0;
    for (const auto& fn : functions) {
        for (const auto& bb : fn.blocks) {
            for (const auto& insn : bb.instrs) {
                if (!insn.dead) ++live;
            }
        }
    }
    return live;
}

IrModule IrBuilder::Build(
    const std::string& module_name,
    const analysis::ControlFlowGraph& cfg) {
    IrModule mod;
    mod.name = module_name;

    IrFunction fn;
    fn.start_pc = cfg.entry_pc;
    fn.name = module_name;

    for (const auto& src_bb : cfg.blocks) {
        IrBasicBlock bb;
        bb.start_pc = src_bb.start_pc;
        bb.end_pc = src_bb.end_pc;
        bb.successors = src_bb.successors;
        bb.predecessors = src_bb.predecessors;
        bb.instrs.reserve(src_bb.instructions.size());

        for (std::size_t i = 0; i < src_bb.instructions.size(); ++i) {
            const auto& d = src_bb.instructions[i];
            IrInstr ir;
            ir.pc = d.pc;
            ir.raw = d.raw;
            ir.decoded = d;
            ir.op = ClassifyOp(d);
            ir.dst = GetDstGpr(d, ir.writes_gpr);
            ir.is_delay_slot = (i > 0 && src_bb.instructions[i - 1].is_branch &&
                                src_bb.instructions[i - 1].has_delay_slot);
            bb.instrs.push_back(std::move(ir));
        }
        fn.blocks.push_back(std::move(bb));
    }

    mod.functions.push_back(std::move(fn));
    return mod;
}

IrOptStats IrBuilder::Optimize(IrModule& module, OptLevel level) {
    IrOptStats stats{};
    if (level == OptLevel::O0) {
        module.opt_stats = stats;
        return stats;
    }

    for (auto& fn : module.functions) {
        for (auto& bb : fn.blocks) {
            // Safe intra-block constant tracking for O2
            std::array<bool, 32> is_const{};
            std::array<u32, 32> const_val{};
            is_const[0] = true;
            const_val[0] = 0;

            auto invalidate_all = [&]() {
                is_const.fill(false);
                is_const[0] = true;
                const_val[0] = 0;
            };

            for (auto& insn : bb.instrs) {
                const auto& d = insn.decoded;

                // O1: Remove standalone NOPs (keep delay slots intact for branch structure)
                if (insn.op == IrOp::Nop && !insn.is_delay_slot) {
                    insn.dead = true;
                    insn.opt_note = "dead nop removed";
                    ++stats.nops_removed;
                    continue;
                }

                // O1: Pure ALU writes to $zero are always architectural no-ops
                if (insn.writes_gpr && insn.dst == 0 && IsPureAluWrite(d.opcode) && !insn.is_delay_slot) {
                    insn.dead = true;
                    insn.opt_note = "dead write to $zero";
                    ++stats.dead_zero_writes_removed;
                    continue;
                }

                // O1: Redundant self-moves (e.g., addu $t0, $t0, $zero)
                if (IsRedundantSelfMove(d) && !insn.is_delay_slot) {
                    insn.dead = true;
                    insn.opt_note = "redundant self-move";
                    ++stats.redundant_moves_removed;
                    continue;
                }

                if (level == OptLevel::O2) {
                    // Never fold across control-flow, system, memory loads, or unsupported ops
                    if (insn.op == IrOp::Branch || insn.op == IrOp::Call ||
                        insn.op == IrOp::Return || insn.op == IrOp::System ||
                        insn.op == IrOp::Fallback || insn.op == IrOp::Load) {
                        invalidate_all();
                        continue;
                    }

                    if (d.opcode == mips::Opcode::Lui && d.rt > 0) {
                        const u32 v = static_cast<u32>(d.uimm) << 16;
                        is_const[d.rt] = true;
                        const_val[d.rt] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = "const lui";
                        ++stats.constants_folded;
                    } else if (d.opcode == mips::Opcode::Addiu && d.rt > 0 && is_const[d.rs]) {
                        const u32 v = const_val[d.rs] + static_cast<u32>(d.imm);
                        is_const[d.rt] = true;
                        const_val[d.rt] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = "const-folded addiu";
                        ++stats.constants_folded;
                    } else if (d.opcode == mips::Opcode::Ori && d.rt > 0 && is_const[d.rs]) {
                        const u32 v = const_val[d.rs] | static_cast<u32>(d.uimm);
                        is_const[d.rt] = true;
                        const_val[d.rt] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = "const-folded ori";
                        ++stats.constants_folded;
                    } else if (d.opcode == mips::Opcode::Andi && d.rt > 0 && is_const[d.rs]) {
                        const u32 v = const_val[d.rs] & static_cast<u32>(d.uimm);
                        is_const[d.rt] = true;
                        const_val[d.rt] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = "const-folded andi";
                        ++stats.constants_folded;
                    } else if (d.opcode == mips::Opcode::Xori && d.rt > 0 && is_const[d.rs]) {
                        const u32 v = const_val[d.rs] ^ static_cast<u32>(d.uimm);
                        is_const[d.rt] = true;
                        const_val[d.rt] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = "const-folded xori";
                        ++stats.constants_folded;
                    } else if ((d.opcode == mips::Opcode::Addu || d.opcode == mips::Opcode::Subu) &&
                               d.rd > 0 && is_const[d.rs] && is_const[d.rt]) {
                        const u32 v = (d.opcode == mips::Opcode::Addu)
                                          ? (const_val[d.rs] + const_val[d.rt])
                                          : (const_val[d.rs] - const_val[d.rt]);
                        is_const[d.rd] = true;
                        const_val[d.rd] = v;
                        insn.has_folded_const = true;
                        insn.folded_u32 = v;
                        insn.opt_note = (d.opcode == mips::Opcode::Addu) ? "const-folded addu" : "const-folded subu";
                        ++stats.constants_folded;
                    } else if (insn.writes_gpr && insn.dst > 0) {
                        is_const[insn.dst] = false;
                    }
                }
            }
        }
    }

    stats.total_optimizations = stats.dead_zero_writes_removed +
                                stats.redundant_moves_removed +
                                stats.nops_removed +
                                stats.constants_folded;
    module.opt_stats = stats;
    return stats;
}

}  // namespace ps2sdk::ir
