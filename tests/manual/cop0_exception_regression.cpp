#include "ps2sdk/ee/ee_runtime.hpp"
#include <cassert>
#include <cstdint>

using namespace ps2sdk;

int main() {
    ee::EeRuntime runtime;
    constexpr u32 kStatusExl = 1u << 1;
    constexpr u32 kStatusErl = 1u << 2;
    constexpr u32 kCauseBd = 1u << 31;

    // A BREAK in the delay slot must report the branch address and set Cause.BD.
    const u32 beq_zero_zero = (0x04u << 26) | 1u;
    assert(runtime.StepInterpreter(0x1000u, beq_zero_zero));
    assert(runtime.IsInDelaySlot());
    assert(runtime.StepInterpreter(0x1004u, 0x0000000Du)); // BREAK
    assert(runtime.GetCop0(14) == 0x1000u);
    assert((runtime.GetCop0(13) & kCauseBd) != 0);
    assert((runtime.GetCop0(12) & kStatusExl) != 0);
    assert(!runtime.IsBranchPending());

    // ERET from EXL returns through EPC and clears EXL.
    assert(runtime.StepInterpreter(0x2000u, 0x42000018u));
    assert(runtime.GetPc() == 0x1000u);
    assert((runtime.GetCop0(12) & kStatusExl) == 0);

    // ERL takes precedence and returns through ErrorEPC.
    runtime.SetCop0(12, kStatusErl);
    runtime.SetCop0(30, 0xBFC00000u);
    assert(runtime.StepInterpreter(0x3000u, 0x42000018u));
    assert(runtime.GetPc() == 0xBFC00000u);
    assert((runtime.GetCop0(12) & kStatusErl) == 0);
    return 0;
}
