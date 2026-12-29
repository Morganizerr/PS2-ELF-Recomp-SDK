#pragma once

#include "ps2sdk/mips/r5900_types.hpp"
#include "ps2sdk/types.hpp"

#include <vector>

namespace ps2sdk::analysis {

struct BasicBlock {
    GuestAddress start_pc = 0;
    GuestAddress end_pc = 0;  // exclusive
    std::vector<mips::DecodedInstruction> instructions;
    std::vector<GuestAddress> successors;
};

struct ControlFlowGraph {
    GuestAddress entry_pc = 0;
    std::vector<BasicBlock> blocks;
};

class CfgBuilder {
public:
    [[nodiscard]] static ControlFlowGraph Build(
        GuestAddress entry_pc,
        const std::vector<mips::DecodedInstruction>& instructions);
};

}  // namespace ps2sdk::analysis
