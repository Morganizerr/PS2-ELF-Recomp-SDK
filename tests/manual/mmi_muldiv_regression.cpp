#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

using namespace ps2sdk;
static u32 mmi(u8 rs, u8 rt, u8 rd, u8 sa, u8 fn) {
    return (0x1cu << 26) | (u32(rs) << 21) | (u32(rt) << 16) |
           (u32(rd) << 11) | (u32(sa) << 6) | fn;
}
int main() {
    ee::EeRuntime cpu;
    // PMULTW: signed word 0 and word 2 multiply into independent 64-bit lanes.
    cpu.SetGpr128(1, {0x00000003fffffffeull, 0x00000004fffffffdull});
    cpu.SetGpr128(2, {0x00000005fffffffcull, 0x00000006fffffffbull});
    const u32 pmultw = mmi(1, 2, 3, 0x0c, 0x09);
    auto dec = mips::R5900Decoder::Decode(0x1000, pmultw);
    assert(dec.opcode == mips::Opcode::Pmultw && dec.is_supported);
    assert(cpu.StepInterpreter(0x1000, pmultw));
    const auto product = cpu.GetGpr128(3);
    assert(static_cast<u32>(product.lo) == 8u);
    assert(static_cast<u32>(product.hi) == 15u);
    // PDIVW: quotient/remainder are retained in the two HI/LO pipelines.
    cpu.SetGpr128(1, {0x00000014ffffffecu, 0x0000001effffffe2ull});
    cpu.SetGpr128(2, {0x00000004fffffffeull, 0x00000006fffffffeull});
    const u32 pdivw = mmi(1, 2, 0, 0x0d, 0x09);
    dec = mips::R5900Decoder::Decode(0x1004, pdivw);
    assert(dec.opcode == mips::Opcode::Pdivw && dec.is_supported);
    assert(cpu.StepInterpreter(0x1004, pdivw));
    assert(static_cast<u32>(cpu.GetLo()) == 10u);
    assert(static_cast<u32>(cpu.GetLo1()) == 15u);

    // PMADDUW: unsigned products accumulate into the independent HI:LO lanes.
    cpu.SetGpr128(10, {0x0000000000000002ull, 0x0000000000000004ull});
    cpu.SetGpr128(11, {0x0000000000000003ull, 0x0000000000000005ull});
    assert(cpu.StepInterpreter(0x1008, mmi(10, 0, 0, 0x08, 0x29))); // PMTHI
    assert(cpu.StepInterpreter(0x100c, mmi(11, 0, 0, 0x09, 0x29))); // PMTLO
    cpu.SetGpr128(1, {0x0000000000000007ull, 0x000000000000000bull});
    cpu.SetGpr128(2, {0x000000000000000du, 0x0000000000000011ull});
    const u32 pmadduw = mmi(1, 2, 3, 0x00, 0x29);
    dec = mips::R5900Decoder::Decode(0x1010, pmadduw);
    assert(dec.opcode == mips::Opcode::Pmadduw && dec.is_supported);
    assert(cpu.StepInterpreter(0x1010, pmadduw));
    const auto accumulated = cpu.GetGpr128(3);
    assert(accumulated.lo == ((2ull << 32) | 3ull) + 7ull * 13ull);
    assert(accumulated.hi == ((4ull << 32) | 5ull) + 11ull * 17ull);
    assert(static_cast<u32>(cpu.GetLo()) == static_cast<u32>(accumulated.lo));
    assert(static_cast<u32>(cpu.GetLo1()) == static_cast<u32>(accumulated.hi));
    std::cout << "MMI multiply/divide/accumulate regression passed\n";
}
