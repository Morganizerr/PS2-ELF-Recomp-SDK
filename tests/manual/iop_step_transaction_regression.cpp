#include "ps2sdk/iop/iop_runtime.hpp"

#include <cstdint>
#include <iostream>

using ps2sdk::iop::IopRuntime;

int main() {
    IopRuntime iop;

    // Unmapped fetch must not decode the Read32 fallback value (zero/NOP).
    iop.SetPc(0x1FC00000u);
    if (iop.StepInstruction() || iop.StepsExecuted() != 0u || iop.GetPc() != 0x1FC00000u) {
        std::cerr << "unmapped fetch changed IOP state\n";
        return 1;
    }

    // A branch whose delay-slot opcode is unsupported must remain retryable.
    iop.SetPc(0x100u);
    iop.Write32(0x100u, 0x10000003u); // BEQ $zero,$zero, +3 -> 0x110
    iop.Write32(0x104u, 0xFC000000u); // unsupported SPECIAL2-like opcode
    if (!iop.StepInstruction() || iop.GetPc() != 0x104u || iop.StepsExecuted() != 1u) {
        std::cerr << "branch did not enter delay slot\n";
        return 2;
    }
    if (iop.StepInstruction() || iop.GetPc() != 0x104u || iop.StepsExecuted() != 1u) {
        std::cerr << "unsupported delay slot consumed branch state\n";
        return 3;
    }
    iop.Write32(0x104u, 0u); // replace with NOP, retry same instruction
    if (!iop.StepInstruction() || iop.GetPc() != 0x110u || iop.StepsExecuted() != 2u) {
        std::cerr << "retry did not commit preserved branch target\n";
        return 4;
    }

    // Unaligned LW is not silently treated as a zero-valued load.
    iop.SetPc(0x120u);
    iop.Write32(0x120u, 0x8C010001u); // LW $at,1($zero)
    if (iop.StepInstruction() || iop.GetPc() != 0x120u || iop.StepsExecuted() != 2u) {
        std::cerr << "unaligned LW was silently executed\n";
        return 5;
    }

    std::cout << "IOP step transaction regression: PASS\n";
    return 0;
}
