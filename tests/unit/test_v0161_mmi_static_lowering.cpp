#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {
using ps2sdk::mips::DecodedInstruction;
using ps2sdk::mips::Opcode;
using ps2sdk::recompiler::StaticRecompiler;

TEST(V0161MmiStaticLowering, MultiplyDividePipelineUsesInterpreterSemantics) {
    constexpr Opcode kOps[] = {
        Opcode::Pmaddw, Opcode::Pmsubw, Opcode::Pmultw, Opcode::Pdivw,
        Opcode::Pmaddh, Opcode::Phmadh, Opcode::Pmsubh, Opcode::Phmsbh,
        Opcode::Pmulth, Opcode::Pdivbw, Opcode::Pmadduw, Opcode::Pmultuw,
        Opcode::Pdivuw,
    };
    for (const auto op : kOps) {
        DecodedInstruction d{};
        d.pc = 0x00100000;
        d.raw = 0x70000000;
        d.opcode = op;
        const auto emitted = StaticRecompiler::TranslateInstruction(d);
        EXPECT_EQ(emitted, "ee.StepInterpreter(0x00100000, 0x70000000);")
            << "Opcode enum value " << static_cast<int>(op)
            << " must not become HandleUnsupported in generated code";
    }
}
} // namespace
