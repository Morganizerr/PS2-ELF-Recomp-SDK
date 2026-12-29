#pragma once

#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/mips/r5900_types.hpp"
#include "ps2sdk/types.hpp"

#include <string>
#include <vector>

namespace ps2sdk::ir {

enum class OptLevel : u8 {
    O0 = 0,
    O1 = 1,
    O2 = 2,
};

enum class IrOp : u8 {
    Nop = 0,
    Const32 = 1,
    Move = 2,
    Alu = 3,
    Load = 4,
    Store = 5,
    Branch = 6,
    Call = 7,
    Return = 8,
    Fpu = 9,
    Mmi = 10,
    System = 11,
    Fallback = 12,
};

struct IrInstr {
    GuestAddress pc = 0;
    u32 raw = 0;
    IrOp op = IrOp::Fallback;
    mips::DecodedInstruction decoded{};
    u8 dst = 0;
    bool writes_gpr = false;
    bool dead = false;
    bool is_delay_slot = false;
    bool has_folded_const = false;
    u32 folded_u32 = 0;
    std::string opt_note;
};

struct IrBasicBlock {
    GuestAddress start_pc = 0;
    GuestAddress end_pc = 0;
    std::vector<IrInstr> instrs;
    std::vector<GuestAddress> successors;
    std::vector<GuestAddress> predecessors;
};

struct IrFunction {
    GuestAddress start_pc = 0;
    std::string name;
    std::vector<IrBasicBlock> blocks;
};

struct IrOptStats {
    std::size_t dead_zero_writes_removed = 0;
    std::size_t redundant_moves_removed = 0;
    std::size_t nops_removed = 0;
    std::size_t constants_folded = 0;
    std::size_t total_optimizations = 0;
};

struct IrModule {
    std::string name;
    std::vector<IrFunction> functions;
    IrOptStats opt_stats{};

    [[nodiscard]] std::size_t TotalInstructions() const noexcept;
    [[nodiscard]] std::size_t LiveInstructions() const noexcept;
};

class IrBuilder {
public:
    [[nodiscard]] static IrModule Build(
        const std::string& module_name,
        const analysis::ControlFlowGraph& cfg);

    static IrOptStats Optimize(IrModule& module, OptLevel level);
};

}  // namespace ps2sdk::ir
