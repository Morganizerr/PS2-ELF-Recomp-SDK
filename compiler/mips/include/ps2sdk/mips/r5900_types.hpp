#pragma once

#include "ps2sdk/types.hpp"

#include <string>
#include <string_view>

namespace ps2sdk::mips {

enum class InstructionFormat {
    Unknown,
    RType,
    IType,
    JType,
    Cop0,
    Cop1,
    Cop2,
    Mmi,
};

enum class InstructionCategory {
    Unknown,
    Special,
    Regimm,
    JType,
    IType,
    Cop0,
    Cop1,
    Cop2,
    Mmi,
};

constexpr std::string_view CategoryToString(InstructionCategory cat) noexcept {
    switch (cat) {
        case InstructionCategory::Special: return "SPECIAL";
        case InstructionCategory::Regimm:  return "REGIMM";
        case InstructionCategory::JType:   return "J_TYPE";
        case InstructionCategory::IType:   return "I_TYPE";
        case InstructionCategory::Cop0:    return "COP0";
        case InstructionCategory::Cop1:    return "COP1";
        case InstructionCategory::Cop2:    return "COP2";
        case InstructionCategory::Mmi:     return "MMI";
        case InstructionCategory::Unknown: return "UNKNOWN";
    }
    return "UNKNOWN";
}

enum class Opcode {
    Invalid,
    // Special / R-Type
    Nop,
    Sll, Srl, Sra, Sllv, Srlv, Srav,
    Jr, Jalr, Movz, Movn, Movci, Syscall, Break, Sync,
    Tge, Tgeu, Tlt, Tltu, Teq, Tne,
    Mfhi, Mthi, Mflo, Mtlo,
    // R5900 shift-amount control register transfers (PS2-specific).
    Mfsa, Mtsa,
    Dsllv, Dsrlv, Dsrav,
    Madd, Maddu, Mult, Multu, Div, Divu, Dmult, Dmultu, Ddiv, Ddivu,
    Mfc2, Mtc2,
    Add, Addu, Sub, Subu,
    And, Or, Xor, Nor,
    Slt, Sltu,
    Dadd, Daddu, Dsub, Dsubu, Dsll, Dsrl, Dsra,
    Dsll32, Dsrl32, Dsra32,
    // I-Type & REGIMM branches
    Beq, Bne, Blez, Bgtz, Bltz, Bgez,
    Bltzal, Bgezal,
    Beql, Bnel, Blezl, Bgtzl, Bltzl, Bgezl, Bltzall, Bgezall,
    Addi, Addiu, Daddiu, Slti, Sltiu,
    Andi, Ori, Xori, Lui,
    Lb, Lh, Lw, Lbu, Lhu, Lwu, Ld, Lq, Lwl, Lwr, Ldl, Ldr,
    Sb, Sh, Sw, Sd, Sq, Swl, Swr, Sdl, Sdr,
    Mtsab, Mtsah,
    Lwc1, Swc1, Lqc2, Sqc2,
    // J-Type
    J, Jal,
    // COP0
    Mfc0, Mtc0, Bc0f, Bc0t, Bc0fl, Bc0tl, Tlbr, Tlbwi, Tlbwr, Tlbp, Eret, Ei, Di,
    // COP1 (FPU single-precision subset)
    Mfc1, Mtc1, Cfc1, Ctc1,
    Bc1f, Bc1t, Bc1fl, Bc1tl,
    AddS, SubS, MulS, DivS, MovS, AbsS, NegS, SqrtS, AddaS,
    SubaS, MulaS, MaddS, MsubS, MaddaS, MsubaS, MaxS, MinS,
    CvtSW, CvtWS, CEqS, CLtS, CLeS,
    // COP2 / VU0 macro recognition (decoded with category COP2)
    Qmfc2, Qmtc2, Cfc2, Ctc2, Vnop, Vwaitq, Vadd, Vsub, Vmul, Vmax, Vmin, VaddBc, VsubBc, VmulBc, VmaddBc, VmulaBc, VmaddaBc, Vmulq, Vaddq, Vopmula, Vopmum, Vabs, Vftoi0, Vdiv, Vsqrt, Vrsqrt, Cop2Macro, Cache,
    // R5900 MMI (128-bit SIMD integer + pipeline 1 multiply/divide)
    Mult1, Multu1, Div1, Divu1, Mfhi1, Mthi1, Mflo1, Mtlo1,
    Paddb, Paddh, Paddw, Padduw,
    Psubb, Psubh, Psubw, Psubuw,
    Pmaxw, Pminw,
    Pand, Por, Pxor, Pnor,
    Pcpyld, Pcpyud, Pcpyh,
    Pcgtw, Pcgth, Pcgtb, Pceqw, Pceqh, Pceqb, Pmaxh, Pminh,
    Paddsw, Psubsw, Paddsh, Psubsh, Paddsb, Psubsb,
    Padduh, Psubuh, Paddub, Psubub,
    Pextlw, Pextlh, Pextlb, Pextuw, Pextuh, Pextub,
    Ppacw, Ppach, Ppacb, Qfsrv,
    Psllh, Psrlh, Psrah, Psllw, Psrlw, Psraw,
    // Additional MMI operations verified against the vendored PS2Recomp
    // instruction field definitions and PCSX2 R5900 opcode table.
    Pabsw, Pabsh, Padsbh, Pext5, Ppac5, Plzcw, Pmfhl, Pmthl,
    Psllvw, Psrlvw, Pmaddw, Pmsubw, Pmfhi, Pmflo, Pinth,
    Pmultw, Pdivw, Pmaddh, Phmadh, Pmsubh, Phmsbh, Pmulth,
    Pdivbw, Pexeh, PrevH, Pexew, Prot3w, Pmadduw, Psravw,
    Pmthi, Pmtlo, Pinteh, Pmultuw, Pdivuw, Pexch, Pexcw,
};

struct DecodedInstruction {
    GuestAddress pc = 0;
    u32 raw = 0;
    u8 primary_opcode = 0;
    Opcode opcode = Opcode::Invalid;
    InstructionFormat format = InstructionFormat::Unknown;
    InstructionCategory category = InstructionCategory::Unknown;
    u8 rs = 0;
    u8 rt = 0;
    u8 rd = 0;
    u8 sa = 0;
    u8 fs = 0;
    u8 ft = 0;
    u8 fd = 0;
    i16 imm = 0;
    u16 uimm = 0;
    u32 target = 0;  // Resolved J/JAL target or PC-relative branch target
    bool is_branch = false;
    bool is_branch_likely = false;
    bool has_delay_slot = false;
    bool is_unconditional_jump = false;
    bool is_call = false;
    bool is_return = false;
    bool is_supported = false;
    std::string note;
};

constexpr std::string_view GprName(u8 reg) noexcept {
    constexpr std::string_view kNames[32] = {
        "$zero", "$at", "$v0", "$v1", "$a0", "$a1", "$a2", "$a3",
        "$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7",
        "$s0", "$s1", "$s2", "$s3", "$s4", "$s5", "$s6", "$s7",
        "$t8", "$t9", "$k0", "$k1", "$gp", "$sp", "$fp", "$ra"
    };
    return reg < 32 ? kNames[reg] : "$inv";
}

}  // namespace ps2sdk::mips
