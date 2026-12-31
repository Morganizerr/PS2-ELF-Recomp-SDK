#pragma once

#include "ps2sdk/mips/r5900_types.hpp"

#include <string>

namespace ps2sdk::mips {

class R5900Decoder {
public:
    [[nodiscard]] static DecodedInstruction Decode(GuestAddress pc, u32 raw);
    [[nodiscard]] static std::string Disassemble(const DecodedInstruction& insn);
    [[nodiscard]] static std::string Disassemble(GuestAddress pc, u32 raw);
};

}  // namespace ps2sdk::mips
