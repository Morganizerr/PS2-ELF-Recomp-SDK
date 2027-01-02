#include "ps2sdk/mips/r5900_decoder.hpp"

#include <iomanip>
#include <sstream>

namespace ps2sdk::mips {

namespace {

std::string Hex32(u32 v) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return oss.str();
}

GuestAddress BranchTarget(GuestAddress pc, i16 imm) noexcept {
    return static_cast<GuestAddress>(
        static_cast<i64>(pc + 4u) + (static_cast<i64>(imm) * 4));
}

GuestAddress JumpTarget(GuestAddress pc, u32 raw) noexcept {
    return ((pc + 4) & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2);
}

}  // namespace

DecodedInstruction R5900Decoder::Decode(GuestAddress pc, u32 raw) {
    DecodedInstruction d;
    d.pc = pc;
    d.raw = raw;

    const u8 op = static_cast<u8>((raw >> 26) & 0x3F);
    d.primary_opcode = op;
    d.rs = static_cast<u8>((raw >> 21) & 0x1F);
    d.rt = static_cast<u8>((raw >> 16) & 0x1F);
    d.rd = static_cast<u8>((raw >> 11) & 0x1F);
    d.sa = static_cast<u8>((raw >> 6) & 0x1F);
    const u8 funct = static_cast<u8>(raw & 0x3F);
    d.uimm = static_cast<u16>(raw & 0xFFFFu);
    d.imm = static_cast<i16>(d.uimm);

    // Canonical NOP (0x00000000)
    if (raw == 0x00000000u) {
        d.opcode = Opcode::Nop;
        d.format = InstructionFormat::RType;
        d.category = InstructionCategory::Special;
        d.is_supported = true;
        return d;
    }

    // SPECIAL (R-Type, op=0x00)
    if (op == 0x00) {
        d.format = InstructionFormat::RType;
        d.category = InstructionCategory::Special;
        d.is_supported = true;
        switch (funct) {
            case 0x00: d.opcode = Opcode::Sll; break;
            case 0x01: d.opcode = Opcode::Movci; break;
            case 0x02: d.opcode = Opcode::Srl; break;
            case 0x03: d.opcode = Opcode::Sra; break;
            case 0x04: d.opcode = Opcode::Sllv; break;
            case 0x06: d.opcode = Opcode::Srlv; break;
            case 0x07: d.opcode = Opcode::Srav; break;
            case 0x08:
                d.opcode = Opcode::Jr;
                d.is_branch = true;
                d.has_delay_slot = true;
                d.is_unconditional_jump = true;
                d.is_return = (d.rs == 31);
                break;
            case 0x09:
                d.opcode = Opcode::Jalr;
                d.is_branch = true;
                d.has_delay_slot = true;
                d.is_unconditional_jump = true;
                d.is_call = true;
                break;
            case 0x0A: d.opcode = Opcode::Movz; break;
            case 0x0B: d.opcode = Opcode::Movn; break;
            case 0x0C: d.opcode = Opcode::Syscall; break;
            case 0x0D: d.opcode = Opcode::Break; break;
            case 0x0F: d.opcode = Opcode::Sync; break;
            case 0x10: d.opcode = Opcode::Mfhi; break;
            case 0x11: d.opcode = Opcode::Mthi; break;
            case 0x12: d.opcode = Opcode::Mflo; break;
            case 0x13: d.opcode = Opcode::Mtlo; break;
            case 0x14: d.opcode = Opcode::Dsllv; break;
            case 0x16: d.opcode = Opcode::Dsrlv; break;
            case 0x17: d.opcode = Opcode::Dsrav; break;
            case 0x18: d.opcode = Opcode::Mult; break;
            case 0x19: d.opcode = Opcode::Multu; break;
            case 0x1A: d.opcode = Opcode::Div; break;
            case 0x1B: d.opcode = Opcode::Divu; break;
            // MIPS III / R5900 64-bit multiply and divide operations.
            case 0x1C: d.opcode = Opcode::Dmult; break;
            case 0x1D: d.opcode = Opcode::Dmultu; break;
            case 0x1E: d.opcode = Opcode::Ddiv; break;
            case 0x1F: d.opcode = Opcode::Ddivu; break;
            case 0x20: d.opcode = Opcode::Add; break;
            case 0x21: d.opcode = Opcode::Addu; break;
            case 0x22: d.opcode = Opcode::Sub; break;
            case 0x23: d.opcode = Opcode::Subu; break;
            case 0x24: d.opcode = Opcode::And; break;
            case 0x25: d.opcode = Opcode::Or; break;
            case 0x26: d.opcode = Opcode::Xor; break;
            case 0x27: d.opcode = Opcode::Nor; break;
            // R5900-specific transfers to/from the SA shift-amount register.
            // These are distinct from REGIMM MTSAB/MTSAH (funct 0x28/0x29).
            case 0x28: d.opcode = Opcode::Mfsa; break;
            case 0x29: d.opcode = Opcode::Mtsa; break;
            case 0x2A: d.opcode = Opcode::Slt; break;
            case 0x2B: d.opcode = Opcode::Sltu; break;
            case 0x2C: d.opcode = Opcode::Dadd; break;
            case 0x2D: d.opcode = Opcode::Daddu; break;
            case 0x2E: d.opcode = Opcode::Dsub; break;
            case 0x2F: d.opcode = Opcode::Dsubu; break;
            case 0x30: d.opcode = Opcode::Tge; break;
            case 0x31: d.opcode = Opcode::Tgeu; break;
            case 0x32: d.opcode = Opcode::Tlt; break;
            case 0x33: d.opcode = Opcode::Tltu; break;
            case 0x34: d.opcode = Opcode::Teq; break;
            case 0x36: d.opcode = Opcode::Tne; break;
            case 0x38: d.opcode = Opcode::Dsll; break;
            case 0x3A: d.opcode = Opcode::Dsrl; break;
            case 0x3B: d.opcode = Opcode::Dsra; break;
            case 0x3C: d.opcode = Opcode::Dsll32; break;
            case 0x3E: d.opcode = Opcode::Dsrl32; break;
            case 0x3F: d.opcode = Opcode::Dsra32; break;
            default:
                d.opcode = Opcode::Invalid;
                d.is_supported = false;
                d.note = "Unsupported SPECIAL funct=" + std::to_string(funct);
                break;
        }
        return d;
    }

    // REGIMM branches (op=0x01)
    if (op == 0x01) {
        d.format = InstructionFormat::IType;
        d.category = InstructionCategory::Regimm;
        d.target = BranchTarget(pc, d.imm);
        d.is_branch = true;
        d.has_delay_slot = true;
        d.is_supported = true;
        switch (d.rt) {
            case 0x00: d.opcode = Opcode::Bltz; break;
            case 0x01: d.opcode = Opcode::Bgez; break;
            case 0x02: d.opcode = Opcode::Bltzl; d.is_branch_likely = true; break;
            case 0x03: d.opcode = Opcode::Bgezl; d.is_branch_likely = true; break;
            case 0x10: d.opcode = Opcode::Bltzal; d.is_call = true; break;
            case 0x11: d.opcode = Opcode::Bgezal; d.is_call = true; break;
            case 0x12: d.opcode = Opcode::Bltzall; d.is_branch_likely = true; d.is_call = true; break;
            case 0x13: d.opcode = Opcode::Bgezall; d.is_branch_likely = true; d.is_call = true; break;
            case 0x18:
                d.opcode = Opcode::Mtsab;
                d.is_branch = false;
                d.has_delay_slot = false;
                break;
            case 0x19:
                d.opcode = Opcode::Mtsah;
                d.is_branch = false;
                d.has_delay_slot = false;
                break;
            default:
                d.opcode = Opcode::Invalid;
                d.is_supported = false;
                d.is_branch = false;
                d.has_delay_slot = false;
                d.note = "Unsupported REGIMM rt=" + std::to_string(d.rt);
                break;
        }
        return d;
    }

    // J / JAL (op=0x02, 0x03)
    if (op == 0x02 || op == 0x03) {
        d.format = InstructionFormat::JType;
        d.category = InstructionCategory::JType;
        d.opcode = (op == 0x02) ? Opcode::J : Opcode::Jal;
        d.target = JumpTarget(pc, raw);
        d.is_branch = true;
        d.has_delay_slot = true;
        d.is_unconditional_jump = (op == 0x02);
        d.is_call = (op == 0x03);
        d.is_supported = true;
        return d;
    }

    // COP0 (op=0x10)
    if (op == 0x10) {
        d.format = InstructionFormat::Cop0;
        d.category = InstructionCategory::Cop0;
        if (d.rs == 0x00) {
            d.opcode = Opcode::Mfc0;
            d.is_supported = true;
        } else if (d.rs == 0x08) {  // BC0 conditional branches
            d.target = BranchTarget(pc, d.imm);
            d.is_branch = true;
            d.has_delay_slot = true;
            d.is_supported = true;
            switch (d.rt & 0x03u) {
                case 0x00: d.opcode = Opcode::Bc0f; break;
                case 0x01: d.opcode = Opcode::Bc0t; break;
                case 0x02: d.opcode = Opcode::Bc0fl; d.is_branch_likely = true; break;
                case 0x03: d.opcode = Opcode::Bc0tl; d.is_branch_likely = true; break;
            }
        } else if (d.rs == 0x04) {
            d.opcode = Opcode::Mtc0;
            d.is_supported = true;
        } else if (d.rs == 0x10 && (raw & 0x3Fu) == 0x01u) {
            d.opcode = Opcode::Tlbr;
            d.is_supported = true;
        } else if (d.rs == 0x10 && (raw & 0x3Fu) == 0x02u) {
            d.opcode = Opcode::Tlbwi;
            d.is_supported = true;
        } else if (d.rs == 0x10 && (raw & 0x3Fu) == 0x06u) {
            d.opcode = Opcode::Tlbwr;
            d.is_supported = true;
        } else if (d.rs == 0x10 && (raw & 0x3Fu) == 0x08u) {
            d.opcode = Opcode::Tlbp;
            d.is_supported = true;
        } else if (raw == 0x42000018u) {
            d.opcode = Opcode::Eret;
            d.is_branch = true;
            d.is_unconditional_jump = true;
            d.is_supported = true;
        } else if (raw == 0x42000038u) {
            d.opcode = Opcode::Ei;
            d.is_supported = true;
        } else if (raw == 0x42000039u) {
            d.opcode = Opcode::Di;
            d.is_supported = true;
        } else {
            d.note = "Unsupported COP0 rs=" + std::to_string(d.rs) + " funct=" + std::to_string(funct);
        }
        return d;
    }

    // COP1 (FPU, op=0x11)
    if (op == 0x11) {
        d.format = InstructionFormat::Cop1;
        d.category = InstructionCategory::Cop1;
        d.ft = d.rt;
        d.fs = d.rd;
        d.fd = d.sa;
        if (d.rs == 0x00) {
            d.opcode = Opcode::Mfc1;
            d.is_supported = true;
        } else if (d.rs == 0x02) {
            d.opcode = Opcode::Cfc1;
            d.is_supported = true;
        } else if (d.rs == 0x04) {
            d.opcode = Opcode::Mtc1;
            d.is_supported = true;
        } else if (d.rs == 0x06) {
            d.opcode = Opcode::Ctc1;
            d.is_supported = true;
        } else if (d.rs == 0x08) {  // BC1 conditional branches
            d.target = BranchTarget(pc, d.imm);
            d.is_branch = true;
            d.has_delay_slot = true;
            d.is_supported = true;
            switch (d.rt & 0x03u) {
                case 0x00: d.opcode = Opcode::Bc1f; break;
                case 0x01: d.opcode = Opcode::Bc1t; break;
                case 0x02: d.opcode = Opcode::Bc1fl; d.is_branch_likely = true; break;
                case 0x03: d.opcode = Opcode::Bc1tl; d.is_branch_likely = true; break;
            }
        } else if (d.rs == 0x10) {  // Single-precision
            d.is_supported = true;
            switch (funct) {
                case 0x00: d.opcode = Opcode::AddS; break;
                case 0x01: d.opcode = Opcode::SubS; break;
                case 0x02: d.opcode = Opcode::MulS; break;
                case 0x03: d.opcode = Opcode::DivS; break;
                case 0x04: d.opcode = Opcode::SqrtS; break;
                case 0x05: d.opcode = Opcode::AbsS; break;
                case 0x06: d.opcode = Opcode::MovS; break;
                case 0x07: d.opcode = Opcode::NegS; break;
                case 0x18: d.opcode = Opcode::AddaS; break;
                case 0x19: d.opcode = Opcode::SubaS; break;
                case 0x1A: d.opcode = Opcode::MulaS; break;
                case 0x1C: d.opcode = Opcode::MaddS; break;
                case 0x1D: d.opcode = Opcode::MsubS; break;
                case 0x1E: d.opcode = Opcode::MaddaS; break;
                case 0x1F: d.opcode = Opcode::MsubaS; break;
                case 0x24: d.opcode = Opcode::CvtWS; break;
                case 0x28: d.opcode = Opcode::MaxS; break;
                case 0x29: d.opcode = Opcode::MinS; break;
                case 0x32: d.opcode = Opcode::CEqS; break;
                case 0x34: d.opcode = Opcode::CLtS; break;
                case 0x36: d.opcode = Opcode::CLeS; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported COP1.S funct=" + std::to_string(funct);
                    break;
            }
        } else if (d.rs == 0x14 && funct == 0x20) {  // CVT.S.W
            d.opcode = Opcode::CvtSW;
            d.is_supported = true;
        } else {
            d.note = "Unsupported COP1 rs=" + std::to_string(d.rs) + " funct=" + std::to_string(funct);
        }
        return d;
    }

    // COP2 / VU0 macro mode (op=0x12)
    if (op == 0x12) {
        d.format = InstructionFormat::Cop2;
        d.category = InstructionCategory::Cop2;
        d.ft = d.rt;
        d.fs = d.rd;
        d.fd = d.sa;
        if (d.rs == 0x00) {
            d.opcode = Opcode::Mfc2;
            d.is_supported = true;
        } else if (d.rs == 0x01) {
            d.opcode = Opcode::Qmfc2;
            d.is_supported = true;
        } else if (d.rs == 0x02) {
            d.opcode = Opcode::Cfc2;
            d.is_supported = true;
        } else if (d.rs == 0x04) {
            d.opcode = Opcode::Mtc2;
            d.is_supported = true;
        } else if (d.rs == 0x05) {
            d.opcode = Opcode::Qmtc2;
            d.is_supported = true;
        } else if (d.rs == 0x06) {
            d.opcode = Opcode::Ctc2;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && d.rt == 0 && d.rd == 0 && (raw & 0x7FFu) == 0x2FFu) {
            d.opcode = Opcode::Vnop;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && d.rt == 0 && d.rd == 0 && (raw & 0x7FFu) == 0x3BFu) {
            d.opcode = Opcode::Vwaitq;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x28u) {
            d.opcode = Opcode::Vadd;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x2Au) {
            d.opcode = Opcode::Vmul;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x2Bu) {
            d.opcode = Opcode::Vmax;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x2Cu) {
            d.opcode = Opcode::Vsub;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x2Fu) {
            d.opcode = Opcode::Vmin;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct <= 0x03u) {
            d.opcode = Opcode::VaddBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct >= 0x04u && funct <= 0x07u) {
            d.opcode = Opcode::VsubBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct >= 0x18u && funct <= 0x1Bu) {
            d.opcode = Opcode::VmulBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct >= 0x3Cu && funct <= 0x3Fu && d.fd == 6u) {
            d.opcode = Opcode::VmulaBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct >= 0x3Cu && funct <= 0x3Fu && d.fd == 2u) {
            d.opcode = Opcode::VmaddaBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct >= 0x08u && funct <= 0x0Bu) {
            d.opcode = Opcode::VmaddBc;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x1Cu) {
            d.opcode = Opcode::Vmulq;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x20u) {
            d.opcode = Opcode::Vaddq;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && funct == 0x2Eu) {
            d.opcode = Opcode::Vopmum;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && (raw & 0x7FFu) == 0x2FEu) {
            d.opcode = Opcode::Vopmula;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && (raw & 0x7FFu) == 0x1FDu) {
            d.opcode = Opcode::Vabs;
            d.is_supported = true;
        } else if ((d.rs & 0x10u) != 0 && (raw & 0x7FFu) == 0x17Cu) {
            d.opcode = Opcode::Vftoi0;
            d.is_supported = true;
        } else if ((d.raw & 0xFE0007FFu) == 0x4A0003BCu) {
            d.opcode = Opcode::Vdiv;
            d.is_supported = true;
        } else if ((d.raw & 0xFE0007FFu) == 0x4A0003BDu) {
            d.opcode = Opcode::Vsqrt;
            d.is_supported = true;
        } else if ((d.raw & 0xFE0007FFu) == 0x4A0003BEu) {
            d.opcode = Opcode::Vrsqrt;
            d.is_supported = true;
        } else {
            d.opcode = Opcode::Cop2Macro;
            d.is_supported = false;
            d.note = "COP2/VU0 macro instruction rs=" + std::to_string(d.rs) +
                     " funct=" + std::to_string(funct) + " not yet translated";
        }
        return d;
    }

    // R5900 MMI (opcode 0x1C)
    if (op == 0x1C) {
        d.format = InstructionFormat::Mmi;
        d.category = InstructionCategory::Mmi;
        if (funct == 0x00) { d.opcode = Opcode::Madd; d.is_supported = true; return d; }
        if (funct == 0x01) { d.opcode = Opcode::Maddu; d.is_supported = true; return d; }
        if (funct == 0x10) { d.opcode = Opcode::Mfhi1; d.is_supported = true; return d; }
        if (funct == 0x11) { d.opcode = Opcode::Mthi1; d.is_supported = true; return d; }
        if (funct == 0x12) { d.opcode = Opcode::Mflo1; d.is_supported = true; return d; }
        if (funct == 0x13) { d.opcode = Opcode::Mtlo1; d.is_supported = true; return d; }
        if (funct == 0x18) { d.opcode = Opcode::Mult1; d.is_supported = true; return d; }
        if (funct == 0x19) { d.opcode = Opcode::Multu1; d.is_supported = true; return d; }
        if (funct == 0x1A) { d.opcode = Opcode::Div1; d.is_supported = true; return d; }
        if (funct == 0x1B) { d.opcode = Opcode::Divu1; d.is_supported = true; return d; }
        if (funct == 0x34) { d.opcode = Opcode::Psllh; d.is_supported = true; return d; }
        if (funct == 0x36) { d.opcode = Opcode::Psrlh; d.is_supported = true; return d; }
        if (funct == 0x37) { d.opcode = Opcode::Psrah; d.is_supported = true; return d; }
        if (funct == 0x3C) { d.opcode = Opcode::Psllw; d.is_supported = true; return d; }
        if (funct == 0x3E) { d.opcode = Opcode::Psrlw; d.is_supported = true; return d; }
        if (funct == 0x3F) { d.opcode = Opcode::Psraw; d.is_supported = true; return d; }

        if (funct == 0x08) {  // MMI0; sa is the MMI0 sub-function
            switch (d.sa) {
                case 0x00: d.opcode = Opcode::Paddw; break;
                case 0x01: d.opcode = Opcode::Psubw; break;
                case 0x02: d.opcode = Opcode::Pcgtw; break;
                case 0x03: d.opcode = Opcode::Pmaxw; break;
                case 0x04: d.opcode = Opcode::Paddh; break;
                case 0x05: d.opcode = Opcode::Psubh; break;
                case 0x06: d.opcode = Opcode::Pcgth; break;
                case 0x07: d.opcode = Opcode::Pmaxh; break;
                case 0x08: d.opcode = Opcode::Paddb; break;
                case 0x09: d.opcode = Opcode::Psubb; break;
                case 0x0A: d.opcode = Opcode::Pcgtb; break;
                case 0x10: d.opcode = Opcode::Paddsw; break;
                case 0x11: d.opcode = Opcode::Psubsw; break;
                case 0x12: d.opcode = Opcode::Pextlw; break;
                case 0x13: d.opcode = Opcode::Ppacw; break;
                case 0x14: d.opcode = Opcode::Paddsh; break;
                case 0x15: d.opcode = Opcode::Psubsh; break;
                case 0x16: d.opcode = Opcode::Pextlh; break;
                case 0x17: d.opcode = Opcode::Ppach; break;
                case 0x18: d.opcode = Opcode::Paddsb; break;
                case 0x19: d.opcode = Opcode::Psubsb; break;
                case 0x1A: d.opcode = Opcode::Pextlb; break;
                case 0x1B: d.opcode = Opcode::Ppacb; break;
                case 0x1E: d.opcode = Opcode::Pext5; break;
                case 0x1F: d.opcode = Opcode::Ppac5; break;
                default: d.is_supported = false; d.note = "Unsupported MMI0 sa=" + std::to_string(d.sa); break;
            }
        } else if (funct == 0x28) {  // MMI1
            switch (d.sa) {
                case 0x01: d.opcode = Opcode::Pabsw; break;
                case 0x02: d.opcode = Opcode::Pceqw; break;
                case 0x03: d.opcode = Opcode::Pminw; break;
                case 0x04: d.opcode = Opcode::Padsbh; break;
                case 0x05: d.opcode = Opcode::Pabsh; break;
                case 0x06: d.opcode = Opcode::Pceqh; break;
                case 0x07: d.opcode = Opcode::Pminh; break;
                case 0x0A: d.opcode = Opcode::Pceqb; break;
                case 0x10: d.opcode = Opcode::Padduw; break;
                case 0x11: d.opcode = Opcode::Psubuw; break;
                case 0x12: d.opcode = Opcode::Pextuw; break;
                case 0x14: d.opcode = Opcode::Padduh; break;
                case 0x15: d.opcode = Opcode::Psubuh; break;
                case 0x16: d.opcode = Opcode::Pextuh; break;
                case 0x18: d.opcode = Opcode::Paddub; break;
                case 0x19: d.opcode = Opcode::Psubub; break;
                case 0x1A: d.opcode = Opcode::Pextub; break;
                case 0x1B: d.opcode = Opcode::Qfsrv; break;
                default: d.is_supported = false; d.note = "Unsupported MMI1 sa=" + std::to_string(d.sa); break;
            }
        } else if (funct == 0x09) {  // MMI2
            switch (d.sa) {
                case 0x00: d.opcode = Opcode::Pmaddw; break;
                case 0x02: d.opcode = Opcode::Psllvw; break;
                case 0x03: d.opcode = Opcode::Psrlvw; break;
                case 0x04: d.opcode = Opcode::Pmsubw; break;
                case 0x08: d.opcode = Opcode::Pmfhi; break;
                case 0x09: d.opcode = Opcode::Pmflo; break;
                case 0x0A: d.opcode = Opcode::Pinth; break;
                case 0x0C: d.opcode = Opcode::Pmultw; break;
                case 0x0D: d.opcode = Opcode::Pdivw; break;
                case 0x0E: d.opcode = Opcode::Pcpyld; break;
                case 0x10: d.opcode = Opcode::Pmaddh; break;
                case 0x11: d.opcode = Opcode::Phmadh; break;
                case 0x12: d.opcode = Opcode::Pand; break;
                case 0x13: d.opcode = Opcode::Pxor; break;
                case 0x14: d.opcode = Opcode::Pmsubh; break;
                case 0x15: d.opcode = Opcode::Phmsbh; break;
                case 0x1A: d.opcode = Opcode::Pexeh; break;
                case 0x1B: d.opcode = Opcode::PrevH; break;
                case 0x1C: d.opcode = Opcode::Pmulth; break;
                case 0x1D: d.opcode = Opcode::Pdivbw; break;
                case 0x1E: d.opcode = Opcode::Pexew; break;
                case 0x1F: d.opcode = Opcode::Prot3w; break;
                default: d.is_supported = false; d.note = "Unsupported MMI2 sa=" + std::to_string(d.sa); break;
            }
        } else if (funct == 0x29) {  // MMI3
            switch (d.sa) {
                case 0x00: d.opcode = Opcode::Pmadduw; break;
                case 0x03: d.opcode = Opcode::Psravw; break;
                case 0x08: d.opcode = Opcode::Pmthi; break;
                case 0x09: d.opcode = Opcode::Pmtlo; break;
                case 0x0A: d.opcode = Opcode::Pinteh; break;
                case 0x0C: d.opcode = Opcode::Pmultuw; break;
                case 0x0D: d.opcode = Opcode::Pdivuw; break;
                case 0x0E: d.opcode = Opcode::Pcpyud; break;
                case 0x12: d.opcode = Opcode::Por; break;
                case 0x13: d.opcode = Opcode::Pnor; break;
                case 0x1A: d.opcode = Opcode::Pexch; break;
                case 0x1B: d.opcode = Opcode::Pcpyh; break;
                case 0x1E: d.opcode = Opcode::Pexcw; break;
                default: d.is_supported = false; d.note = "Unsupported MMI3 sa=" + std::to_string(d.sa); break;
            }
        } else if (funct == 0x30) {  // PMFHL: move selected HI/LO pipeline fields to a GPR pair
            d.opcode = Opcode::Pmfhl;
            if (d.sa > 4) {
                d.is_supported = false;
                d.note = "Unsupported PMFHL mode=" + std::to_string(d.sa);
            }
        } else if (funct == 0x31) {  // PMTHL.LW is the architecturally defined write form
            d.opcode = Opcode::Pmthl;
            if (d.sa != 0) {
                d.is_supported = false;
                d.note = "Unsupported PMTHL mode=" + std::to_string(d.sa);
            }
        } else {
            d.is_supported = false;
            d.note = "Unsupported MMI funct=" + std::to_string(funct);
        }
        if (d.opcode != Opcode::Invalid && d.note.empty()) d.is_supported = true;
        if (d.is_supported && d.opcode == Opcode::Invalid) {
            d.is_supported = false;
            d.note = "Unmapped MMI operation";
        }
        return d;
    }

    // I-Type & load/store
    d.format = InstructionFormat::IType;
    d.category = InstructionCategory::IType;
    d.is_supported = true;
    switch (op) {
        case 0x04: d.opcode = Opcode::Beq;   d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.has_delay_slot = true; break;
        case 0x05: d.opcode = Opcode::Bne;   d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.has_delay_slot = true; break;
        case 0x06: d.opcode = Opcode::Blez;  d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.has_delay_slot = true; break;
        case 0x07: d.opcode = Opcode::Bgtz;  d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.has_delay_slot = true; break;
        case 0x08: d.opcode = Opcode::Addi;  break;
        case 0x09: d.opcode = Opcode::Addiu; break;
        case 0x0A: d.opcode = Opcode::Slti;  break;
        case 0x0B: d.opcode = Opcode::Sltiu; break;
        case 0x0C: d.opcode = Opcode::Andi;  break;
        case 0x0D: d.opcode = Opcode::Ori;   break;
        case 0x0E: d.opcode = Opcode::Xori;  break;
        case 0x0F: d.opcode = Opcode::Lui;   break;
        case 0x14: d.opcode = Opcode::Beql;  d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.is_branch_likely = true; d.has_delay_slot = true; break;
        case 0x15: d.opcode = Opcode::Bnel;  d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.is_branch_likely = true; d.has_delay_slot = true; break;
        case 0x16: d.opcode = Opcode::Blezl; d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.is_branch_likely = true; d.has_delay_slot = true; break;
        case 0x17: d.opcode = Opcode::Bgtzl; d.target = BranchTarget(pc, d.imm); d.is_branch = true; d.is_branch_likely = true; d.has_delay_slot = true; break;
        case 0x19: d.opcode = Opcode::Daddiu; break;
        case 0x1A: d.opcode = Opcode::Ldl;   break;
        case 0x1B: d.opcode = Opcode::Ldr;   break;
        case 0x1E: d.opcode = Opcode::Lq;    break;
        case 0x1F: d.opcode = Opcode::Sq;    break;
        case 0x20: d.opcode = Opcode::Lb;    break;
        case 0x21: d.opcode = Opcode::Lh;    break;
        case 0x22: d.opcode = Opcode::Lwl;   break;
        case 0x23: d.opcode = Opcode::Lw;    break;
        case 0x24: d.opcode = Opcode::Lbu;   break;
        case 0x25: d.opcode = Opcode::Lhu;   break;
        case 0x26: d.opcode = Opcode::Lwr;   break;
        case 0x27: d.opcode = Opcode::Lwu;   break;
        case 0x28: d.opcode = Opcode::Sb;    break;
        case 0x29: d.opcode = Opcode::Sh;    break;
        case 0x2A: d.opcode = Opcode::Swl;   break;
        case 0x2B: d.opcode = Opcode::Sw;    break;
        case 0x2C: d.opcode = Opcode::Sdl;   break;
        case 0x2D: d.opcode = Opcode::Sdr;   break;
        case 0x2F: d.opcode = Opcode::Cache; break;
        case 0x2E: d.opcode = Opcode::Swr;   break;
        case 0x31: d.opcode = Opcode::Lwc1;  d.ft = d.rt; break;
        case 0x36:
            d.opcode = Opcode::Lqc2;
            d.category = InstructionCategory::Cop2;
            d.ft = d.rt;
            d.is_supported = true;
            break;
        case 0x37: d.opcode = Opcode::Ld;    break;
        case 0x39: d.opcode = Opcode::Swc1;  d.ft = d.rt; break;
        case 0x3E:
            d.opcode = Opcode::Sqc2;
            d.category = InstructionCategory::Cop2;
            d.ft = d.rt;
            d.is_supported = true;
            break;
        case 0x3F: d.opcode = Opcode::Sd;    break;
        default:
            d.opcode = Opcode::Invalid;
            d.format = InstructionFormat::Unknown;
            d.category = InstructionCategory::Unknown;
            d.is_supported = false;
            d.note = "Unsupported primary opcode=" + std::to_string(op);
            break;
    }
    return d;
}

std::string R5900Decoder::Disassemble(const DecodedInstruction& d) {
    std::ostringstream o;
    const auto rs = GprName(d.rs);
    const auto rt = GprName(d.rt);
    const auto rd = GprName(d.rd);

    switch (d.opcode) {
        case Opcode::Nop:     return "nop";
        case Opcode::Sync:    return "sync";
        case Opcode::Cache:   return "cache";
        case Opcode::Syscall: return "syscall";
        case Opcode::Break:   return "break";
        case Opcode::Tlbr:    return "tlbr";
        case Opcode::Tlbwi:   return "tlbwi";
        case Opcode::Tlbwr:   return "tlbwr";
        case Opcode::Tlbp:    return "tlbp";
        case Opcode::Eret:    return "eret";
        case Opcode::Ei:      return "ei";
        case Opcode::Di:      return "di";
        case Opcode::Add:     o << "add " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Addu:    o << "addu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Sub:     o << "sub " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Subu:    o << "subu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Dadd:    o << "dadd " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Daddu:   o << "daddu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Dsub:    o << "dsub " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Dsubu:   o << "dsubu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::And:     o << "and " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Or:      o << "or " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Xor:     o << "xor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Nor:     o << "nor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Movz:    o << "movz " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Movn:    o << "movn " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Movci:   o << ((d.rt & 1u) ? "movt " : "movf ") << rd << ", " << rs << ", " << ((d.rt >> 2) & 7u); break;
        case Opcode::Tge:     o << "tge " << rs << ", " << rt; break;
        case Opcode::Tgeu:    o << "tgeu " << rs << ", " << rt; break;
        case Opcode::Tlt:     o << "tlt " << rs << ", " << rt; break;
        case Opcode::Tltu:    o << "tltu " << rs << ", " << rt; break;
        case Opcode::Teq:     o << "teq " << rs << ", " << rt; break;
        case Opcode::Tne:     o << "tne " << rs << ", " << rt; break;
        case Opcode::Slt:     o << "slt " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Sltu:    o << "sltu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Sll:     o << "sll " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Srl:     o << "srl " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Sra:     o << "sra " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Sllv:    o << "sllv " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Srlv:    o << "srlv " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Srav:    o << "srav " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Dsllv:   o << "dsllv " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Dsrlv:   o << "dsrlv " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Dsrav:   o << "dsrav " << rd << ", " << rt << ", " << rs; break;
        case Opcode::Dsll:    o << "dsll " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Dsrl:    o << "dsrl " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Dsra:    o << "dsra " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Dsll32:  o << "dsll32 " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Dsrl32:  o << "dsrl32 " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Dsra32:  o << "dsra32 " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Mfhi:    o << "mfhi " << rd; break;
        case Opcode::Mthi:    o << "mthi " << rs; break;
        case Opcode::Mflo:    o << "mflo " << rd; break;
        case Opcode::Mtlo:    o << "mtlo " << rs; break;
        case Opcode::Mfsa:    o << "mfsa " << rd; break;
        case Opcode::Mtsa:    o << "mtsa " << rs; break;
        case Opcode::Mult:    o << "mult " << rs << ", " << rt; break;
        case Opcode::Multu:   o << "multu " << rs << ", " << rt; break;
        case Opcode::Div:     o << "div " << rs << ", " << rt; break;
        case Opcode::Divu:    o << "divu " << rs << ", " << rt; break;
        case Opcode::Dmult:   o << "dmult " << rs << ", " << rt; break;
        case Opcode::Dmultu:  o << "dmultu " << rs << ", " << rt; break;
        case Opcode::Ddiv:    o << "ddiv " << rs << ", " << rt; break;
        case Opcode::Ddivu:   o << "ddivu " << rs << ", " << rt; break;
        case Opcode::Mfhi1:   o << "mfhi1 " << rd; break;
        case Opcode::Mthi1:   o << "mthi1 " << rs; break;
        case Opcode::Mflo1:   o << "mflo1 " << rd; break;
        case Opcode::Mtlo1:   o << "mtlo1 " << rs; break;
        case Opcode::Mult1:   o << "mult1 " << rs << ", " << rt; break;
        case Opcode::Multu1:  o << "multu1 " << rs << ", " << rt; break;
        case Opcode::Div1:    o << "div1 " << rs << ", " << rt; break;
        case Opcode::Divu1:   o << "divu1 " << rs << ", " << rt; break;
        case Opcode::Jr:      o << "jr " << rs; break;
        case Opcode::Jalr:    o << "jalr " << rd << ", " << rs; break;
        case Opcode::Addi:    o << "addi " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Addiu:   o << "addiu " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Daddiu:  o << "daddiu " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Ldl:     o << "ldl " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Ldr:     o << "ldr " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sdl:     o << "sdl " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sdr:     o << "sdr " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Mtsab:   o << "mtsab " << rs << ", " << d.imm; break;
        case Opcode::Mtsah:   o << "mtsah " << rs << ", " << d.imm; break;
        case Opcode::Slti:    o << "slti " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Sltiu:   o << "sltiu " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Andi:    o << "andi " << rt << ", " << rs << ", " << Hex32(d.uimm); break;
        case Opcode::Ori:     o << "ori " << rt << ", " << rs << ", " << Hex32(d.uimm); break;
        case Opcode::Xori:    o << "xori " << rt << ", " << rs << ", " << Hex32(d.uimm); break;
        case Opcode::Lui:     o << "lui " << rt << ", " << Hex32(d.uimm); break;
        case Opcode::Lb:      o << "lb " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lbu:     o << "lbu " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lh:      o << "lh " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lhu:     o << "lhu " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lw:      o << "lw " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lwu:     o << "lwu " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lwl:     o << "lwl " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lwr:     o << "lwr " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Ld:      o << "ld " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lq:      o << "lq " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sb:      o << "sb " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sh:      o << "sh " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sw:      o << "sw " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Swl:     o << "swl " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Swr:     o << "swr " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sd:      o << "sd " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sq:      o << "sq " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lwc1:    o << "lwc1 $f" << int(d.ft) << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Swc1:    o << "swc1 $f" << int(d.ft) << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lqc2:    o << "lqc2 $vf" << int(d.rt) << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sqc2:    o << "sqc2 $vf" << int(d.rt) << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Beq:     o << "beq " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Bne:     o << "bne " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Blez:    o << "blez " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgtz:    o << "bgtz " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bltz:    o << "bltz " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgez:    o << "bgez " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bltzal:  o << "bltzal " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgezal:  o << "bgezal " << rs << ", " << Hex32(d.target); break;
        case Opcode::Beql:    o << "beql " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Bnel:    o << "bnel " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Blezl:   o << "blezl " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgtzl:   o << "bgtzl " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bltzl:   o << "bltzl " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgezl:   o << "bgezl " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bltzall: o << "bltzall " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgezall: o << "bgezall " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bc0f:    o << "bc0f " << Hex32(d.target); break;
        case Opcode::Bc0t:    o << "bc0t " << Hex32(d.target); break;
        case Opcode::Bc0fl:   o << "bc0fl " << Hex32(d.target); break;
        case Opcode::Bc0tl:   o << "bc0tl " << Hex32(d.target); break;
        case Opcode::Bc1f:    o << "bc1f " << Hex32(d.target); break;
        case Opcode::Bc1t:    o << "bc1t " << Hex32(d.target); break;
        case Opcode::Bc1fl:   o << "bc1fl " << Hex32(d.target); break;
        case Opcode::Bc1tl:   o << "bc1tl " << Hex32(d.target); break;
        case Opcode::J:       o << "j " << Hex32(d.target); break;
        case Opcode::Jal:     o << "jal " << Hex32(d.target); break;
        case Opcode::Mfc0:    o << "mfc0 " << rt << ", $" << int(d.rd); break;
        case Opcode::Mtc0:    o << "mtc0 " << rt << ", $" << int(d.rd); break;
        case Opcode::Mfc1:    o << "mfc1 " << rt << ", $f" << int(d.fs); break;
        case Opcode::Mtc1:    o << "mtc1 " << rt << ", $f" << int(d.fs); break;
        case Opcode::Cfc1:    o << "cfc1 " << rt << ", $" << int(d.fs); break;
        case Opcode::Ctc1:    o << "ctc1 " << rt << ", $" << int(d.fs); break;
        case Opcode::Qmfc2:   o << "qmfc2 " << rt << ", $vf" << int(d.fs); break;
        case Opcode::Qmtc2:   o << "qmtc2 " << rt << ", $vf" << int(d.fs); break;
        case Opcode::Cfc2:    o << "cfc2 " << rt << ", $vi" << int(d.fs); break;
        case Opcode::Ctc2:    o << "ctc2 " << rt << ", $vi" << int(d.fs); break;
        case Opcode::Vnop:    return "vnop";
        case Opcode::Vwaitq:  return "vwaitq";
        case Opcode::Vadd:    return "vadd";
        case Opcode::Vsub:    return "vsub";
        case Opcode::Vmul:    return "vmul";
        case Opcode::Vmax:    return "vmax";
        case Opcode::Vmin:    return "vmin";
        case Opcode::VaddBc:  return "vadd_bc";
        case Opcode::VsubBc:  return "vsub_bc";
        case Opcode::VmulBc:   return "vmul_bc";
        case Opcode::VmulaBc:  return "vmula_bc";
        case Opcode::VmaddBc:  return "vmadd_bc";
        case Opcode::VmaddaBc: return "vmadda_bc";
        case Opcode::Vmulq:    return "vmulq";
        case Opcode::Vaddq:    return "vaddq";
        case Opcode::Vopmula:  return "vopmula";
        case Opcode::Vopmum:   return "vopmum";
        case Opcode::Vabs:     return "vabs";
        case Opcode::Vftoi0:   return "vftoi0";
        case Opcode::Vdiv:     return "vdiv";
        case Opcode::Vsqrt:    return "vsqrt";
        case Opcode::Vrsqrt:   return "vrsqrt";
        case Opcode::Paddb:   o << "paddb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddh:   o << "paddh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddw:   o << "paddw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Padduw:  o << "padduw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubb:   o << "psubb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubh:   o << "psubh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubw:   o << "psubw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubuw:  o << "psubuw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmaxw:   o << "pmaxw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pminw:   o << "pminw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pand:    o << "pand " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Por:     o << "por " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pxor:    o << "pxor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pnor:    o << "pnor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pcpyld:  o << "pcpyld " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pcpyud:  o << "pcpyud " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pcpyh:   o << "pcpyh " << rd << ", " << rt; break;
        case Opcode::Pcgtw:   o << "pcgtw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pcgth:   o << "pcgth " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pcgtb:   o << "pcgtb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pceqw:   o << "pceqw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pceqh:   o << "pceqh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pceqb:   o << "pceqb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmaxh:   o << "pmaxh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pminh:   o << "pminh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddsw:  o << "paddsw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubsw:  o << "psubsw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddsh:  o << "paddsh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubsh:  o << "psubsh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddsb:  o << "paddsb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubsb:  o << "psubsb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Padduh:  o << "padduh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubuh:  o << "psubuh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Paddub:  o << "paddub " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubub:  o << "psubub " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextlw:  o << "pextlw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextlh:  o << "pextlh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextlb:  o << "pextlb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextuw:  o << "pextuw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextuh:  o << "pextuh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pextub:  o << "pextub " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Ppacw:   o << "ppacw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Ppach:   o << "ppach " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Ppacb:   o << "ppacb " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Qfsrv:   o << "qfsrv " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psllh:   o << "psllh " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Psrlh:   o << "psrlh " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Psrah:   o << "psrah " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Psllw:   o << "psllw " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Psrlw:   o << "psrlw " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Psraw:   o << "psraw " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Pabsw: o << "pabsw " << rd << ", " << rt; break;
        case Opcode::Pabsh: o << "pabsh " << rd << ", " << rt; break;
        case Opcode::Padsbh: o << "padsbh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pext5: o << "pext5 " << rd << ", " << rt; break;
        case Opcode::Ppac5: o << "ppac5 " << rd << ", " << rt; break;
        case Opcode::Plzcw: o << "plzcw " << rd << ", " << rt; break;
        case Opcode::Pmfhl: o << "pmfhl " << rd; break;
        case Opcode::Pmthl: o << "pmthl " << rt; break;
        case Opcode::Psllvw: o << "psllvw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psrlvw: o << "psrlvw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmaddw: o << "pmaddw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmsubw: o << "pmsubw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmfhi: o << "pmfhi " << rd; break;
        case Opcode::Pmflo: o << "pmflo " << rd; break;
        case Opcode::Pinth: o << "pinth " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmultw: o << "pmultw " << rs << ", " << rt; break;
        case Opcode::Pdivw: o << "pdivw " << rs << ", " << rt; break;
        case Opcode::Pmaddh: o << "pmaddh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Phmadh: o << "phmadh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmsubh: o << "pmsubh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Phmsbh: o << "phmsbh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmulth: o << "pmulth " << rs << ", " << rt; break;
        case Opcode::Pdivbw: o << "pdivbw " << rs << ", " << rt; break;
        case Opcode::Pexeh: o << "pexeh " << rd << ", " << rt; break;
        case Opcode::PrevH: o << "prevh " << rd << ", " << rt; break;
        case Opcode::Pexew: o << "pexew " << rd << ", " << rt; break;
        case Opcode::Prot3w: o << "prot3w " << rd << ", " << rt; break;
        case Opcode::Pmadduw: o << "pmadduw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psravw: o << "psravw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmthi: o << "pmthi " << rt; break;
        case Opcode::Pmtlo: o << "pmtlo " << rt; break;
        case Opcode::Pinteh: o << "pinteh " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pmultuw: o << "pmultuw " << rs << ", " << rt; break;
        case Opcode::Pdivuw: o << "pdivuw " << rs << ", " << rt; break;
        case Opcode::Pexch: o << "pexch " << rd << ", " << rt; break;
        case Opcode::Pexcw: o << "pexcw " << rd << ", " << rt; break;
        case Opcode::AddS:    o << "add.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::SubS:    o << "sub.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MulS:    o << "mul.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::DivS:    o << "div.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::SqrtS:   o << "sqrt.s $f" << int(d.fd) << ", $f" << int(d.ft); break;
        case Opcode::AbsS:    o << "abs.s $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::NegS:    o << "neg.s $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::MovS:    o << "mov.s $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::AddaS:   o << "adda.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::SubaS:   o << "suba.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MulaS:   o << "mula.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MaddS:   o << "madd.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MsubS:   o << "msub.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MaddaS:  o << "madda.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MsubaS:  o << "msuba.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MaxS:    o << "max.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MinS:    o << "min.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::CvtSW:   o << "cvt.s.w $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::CvtWS:   o << "cvt.w.s $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::CEqS:    o << "c.eq.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::CLtS:    o << "c.lt.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::CLeS:    o << "c.le.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        default:
            o << ".word " << Hex32(d.raw) << " ; [" << CategoryToString(d.category) << "] "
              << (d.note.empty() ? "unsupported" : d.note);
            break;
    }
    return o.str();
}

std::string R5900Decoder::Disassemble(GuestAddress pc, u32 raw) {
    return Disassemble(Decode(pc, raw));
}

}  // namespace ps2sdk::mips
