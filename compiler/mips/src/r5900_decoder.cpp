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
        static_cast<i64>(pc + 4) + (static_cast<i32>(imm) << 2));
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
        d.is_supported = true;
        return d;
    }

    // SPECIAL (R-Type)
    if (op == 0x00) {
        d.format = InstructionFormat::RType;
        d.is_supported = true;
        switch (funct) {
            case 0x00: d.opcode = Opcode::Sll; break;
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
            case 0x18: d.opcode = Opcode::Mult; break;
            case 0x19: d.opcode = Opcode::Multu; break;
            case 0x1A: d.opcode = Opcode::Div; break;
            case 0x1B: d.opcode = Opcode::Divu; break;
            case 0x20: d.opcode = Opcode::Add; break;
            case 0x21: d.opcode = Opcode::Addu; break;
            case 0x22: d.opcode = Opcode::Sub; break;
            case 0x23: d.opcode = Opcode::Subu; break;
            case 0x24: d.opcode = Opcode::And; break;
            case 0x25: d.opcode = Opcode::Or; break;
            case 0x26: d.opcode = Opcode::Xor; break;
            case 0x27: d.opcode = Opcode::Nor; break;
            case 0x2A: d.opcode = Opcode::Slt; break;
            case 0x2B: d.opcode = Opcode::Sltu; break;
            case 0x2C: d.opcode = Opcode::Dadd; break;
            case 0x2D: d.opcode = Opcode::Daddu; break;
            case 0x2E: d.opcode = Opcode::Dsub; break;
            case 0x2F: d.opcode = Opcode::Dsubu; break;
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

    // REGIMM branches
    if (op == 0x01) {
        d.format = InstructionFormat::IType;
        d.target = BranchTarget(pc, d.imm);
        d.is_branch = true;
        d.has_delay_slot = true;
        d.is_supported = true;
        switch (d.rt) {
            case 0x00: d.opcode = Opcode::Bltz; break;
            case 0x01: d.opcode = Opcode::Bgez; break;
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

    // J / JAL
    if (op == 0x02 || op == 0x03) {
        d.format = InstructionFormat::JType;
        d.opcode = (op == 0x02) ? Opcode::J : Opcode::Jal;
        d.target = JumpTarget(pc, raw);
        d.is_branch = true;
        d.has_delay_slot = true;
        d.is_unconditional_jump = (op == 0x02);
        d.is_call = (op == 0x03);
        d.is_supported = true;
        return d;
    }

    // COP0
    if (op == 0x10) {
        d.format = InstructionFormat::Cop0;
        if (d.rs == 0x00) {
            d.opcode = Opcode::Mfc0;
            d.is_supported = true;
        } else if (d.rs == 0x04) {
            d.opcode = Opcode::Mtc0;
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
            d.note = "Unsupported COP0 encoding";
        }
        return d;
    }

    // COP1 (FPU)
    if (op == 0x11) {
        d.format = InstructionFormat::Cop1;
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
        } else if (d.rs == 0x10) {  // Single-precision
            d.is_supported = true;
            switch (funct) {
                case 0x00: d.opcode = Opcode::AddS; break;
                case 0x01: d.opcode = Opcode::SubS; break;
                case 0x02: d.opcode = Opcode::MulS; break;
                case 0x03: d.opcode = Opcode::DivS; break;
                case 0x06: d.opcode = Opcode::MovS; break;
                case 0x18: d.opcode = Opcode::AddaS; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported COP1.S funct=" + std::to_string(funct);
                    break;
            }
        } else {
            d.note = "Unsupported COP1 rs=" + std::to_string(d.rs);
        }
        return d;
    }

    // R5900 MMI (opcode 0x1C)
    if (op == 0x1C) {
        d.format = InstructionFormat::Mmi;
        if (funct == 0x08) {  // MMI0
            d.is_supported = true;
            switch (d.sa) {
                case 0x00: d.opcode = Opcode::Paddw; break;
                case 0x01: d.opcode = Opcode::Psubw; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported MMI0 sa=" + std::to_string(d.sa);
                    break;
            }
        } else if (funct == 0x28) {  // MMI1 (verified via crt0 0x70000c28..0x7000fc28 = PADDUW)
            d.is_supported = true;
            switch (d.sa) {
                case 0x10: d.opcode = Opcode::Padduw; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported MMI1 sa=" + std::to_string(d.sa);
                    break;
            }
        } else if (funct == 0x09) {  // MMI2
            d.is_supported = true;
            switch (d.sa) {
                case 0x0E: d.opcode = Opcode::Pcpyld; break;
                case 0x12: d.opcode = Opcode::Pand; break;
                case 0x13: d.opcode = Opcode::Pxor; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported MMI2 sa=" + std::to_string(d.sa);
                    break;
            }
        } else if (funct == 0x29) {  // MMI3
            d.is_supported = true;
            switch (d.sa) {
                case 0x0E: d.opcode = Opcode::Pcpyud; break;
                case 0x12: d.opcode = Opcode::Por; break;
                case 0x13: d.opcode = Opcode::Pnor; break;
                default:
                    d.is_supported = false;
                    d.note = "Unsupported MMI3 sa=" + std::to_string(d.sa);
                    break;
            }
        } else {
            d.note = "Unsupported MMI funct=" + std::to_string(funct);
        }
        return d;
    }

    // I-Type
    d.format = InstructionFormat::IType;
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
        case 0x1E: d.opcode = Opcode::Lq;    break;
        case 0x1F: d.opcode = Opcode::Sq;    break;
        case 0x20: d.opcode = Opcode::Lb;    break;
        case 0x21: d.opcode = Opcode::Lh;    break;
        case 0x23: d.opcode = Opcode::Lw;    break;
        case 0x24: d.opcode = Opcode::Lbu;   break;
        case 0x25: d.opcode = Opcode::Lhu;   break;
        case 0x28: d.opcode = Opcode::Sb;    break;
        case 0x29: d.opcode = Opcode::Sh;    break;
        case 0x2B: d.opcode = Opcode::Sw;    break;
        case 0x37: d.opcode = Opcode::Ld;    break;
        case 0x3F: d.opcode = Opcode::Sd;    break;
        default:
            d.opcode = Opcode::Invalid;
            d.format = InstructionFormat::Unknown;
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
        case Opcode::Syscall: return "syscall";
        case Opcode::Break:   return "break";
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
        case Opcode::Slt:     o << "slt " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Sltu:    o << "sltu " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Sll:     o << "sll " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Srl:     o << "srl " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
        case Opcode::Sra:     o << "sra " << rd << ", " << rt << ", " << static_cast<int>(d.sa); break;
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
        case Opcode::Mult:    o << "mult " << rs << ", " << rt; break;
        case Opcode::Multu:   o << "multu " << rs << ", " << rt; break;
        case Opcode::Div:     o << "div " << rs << ", " << rt; break;
        case Opcode::Divu:    o << "divu " << rs << ", " << rt; break;
        case Opcode::Jr:      o << "jr " << rs; break;
        case Opcode::Jalr:    o << "jalr " << rd << ", " << rs; break;
        case Opcode::Addi:    o << "addi " << rt << ", " << rs << ", " << d.imm; break;
        case Opcode::Addiu:   o << "addiu " << rt << ", " << rs << ", " << d.imm; break;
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
        case Opcode::Ld:      o << "ld " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Lq:      o << "lq " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sb:      o << "sb " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sh:      o << "sh " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sw:      o << "sw " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sd:      o << "sd " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Sq:      o << "sq " << rt << ", " << d.imm << "(" << rs << ")"; break;
        case Opcode::Beq:     o << "beq " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Bne:     o << "bne " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Blez:    o << "blez " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgtz:    o << "bgtz " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bltz:    o << "bltz " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgez:    o << "bgez " << rs << ", " << Hex32(d.target); break;
        case Opcode::Beql:    o << "beql " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Bnel:    o << "bnel " << rs << ", " << rt << ", " << Hex32(d.target); break;
        case Opcode::Blezl:   o << "blezl " << rs << ", " << Hex32(d.target); break;
        case Opcode::Bgtzl:   o << "bgtzl " << rs << ", " << Hex32(d.target); break;
        case Opcode::J:       o << "j " << Hex32(d.target); break;
        case Opcode::Jal:     o << "jal " << Hex32(d.target); break;
        case Opcode::Mfc0:    o << "mfc0 " << rt << ", $" << int(d.rd); break;
        case Opcode::Mtc0:    o << "mtc0 " << rt << ", $" << int(d.rd); break;
        case Opcode::Mfc1:    o << "mfc1 " << rt << ", $f" << int(d.fs); break;
        case Opcode::Mtc1:    o << "mtc1 " << rt << ", $f" << int(d.fs); break;
        case Opcode::Cfc1:    o << "cfc1 " << rt << ", $" << int(d.fs); break;
        case Opcode::Ctc1:    o << "ctc1 " << rt << ", $" << int(d.fs); break;
        case Opcode::Paddw:   o << "paddw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Padduw:  o << "padduw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Psubw:   o << "psubw " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pand:    o << "pand " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Por:     o << "por " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pxor:    o << "pxor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::Pnor:    o << "pnor " << rd << ", " << rs << ", " << rt; break;
        case Opcode::AddS:    o << "add.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::SubS:    o << "sub.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MulS:    o << "mul.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::DivS:    o << "div.s $f" << int(d.fd) << ", $f" << int(d.fs) << ", $f" << int(d.ft); break;
        case Opcode::MovS:    o << "mov.s $f" << int(d.fd) << ", $f" << int(d.fs); break;
        case Opcode::AddaS:   o << "adda.s $f" << int(d.fs) << ", $f" << int(d.ft); break;
        default:
            o << ".word " << Hex32(d.raw) << " ; " << (d.note.empty() ? "unsupported" : d.note);
            break;
    }
    return o.str();
}

std::string R5900Decoder::Disassemble(GuestAddress pc, u32 raw) {
    return Disassemble(Decode(pc, raw));
}

}  // namespace ps2sdk::mips
