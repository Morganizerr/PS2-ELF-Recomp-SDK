#include "ps2sdk/recompiler/recompiler.hpp"

#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <queue>
#include <unordered_set>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ps2sdk::recompiler {

namespace {

std::string Hex32(u32 v) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return oss.str();
}

std::string GprSet(u8 rd, const std::string& expr) {
    if (rd == 0) return "// $zero write ignored";
    return "ee.SetGprU32(" + std::to_string(rd) + ", " + expr + ");";
}

std::string GprSet64(u8 rd, const std::string& expr) {
    if (rd == 0) return "// $zero write ignored";
    return "ee.SetGprU64(" + std::to_string(rd) + ", " + expr + ");";
}

std::string BranchCondition(const mips::DecodedInstruction& d) {
    const std::string rs64 = "ee.GetGprU64(" + std::to_string(d.rs) + ")";
    const std::string rt64 = "ee.GetGprU64(" + std::to_string(d.rt) + ")";
    const std::string rs64d = "ee.GetGprI64(" + std::to_string(d.rs) + ")";
    switch (d.opcode) {
        case mips::Opcode::Beq:
        case mips::Opcode::Beql:    return rs64 + " == " + rt64;
        case mips::Opcode::Bne:
        case mips::Opcode::Bnel:    return rs64 + " != " + rt64;
        case mips::Opcode::Blez:
        case mips::Opcode::Blezl:   return rs64d + " <= 0";
        case mips::Opcode::Bgtz:
        case mips::Opcode::Bgtzl:   return rs64d + " > 0";
        case mips::Opcode::Bltz:
        case mips::Opcode::Bltzl:
        case mips::Opcode::Bltzal:
        case mips::Opcode::Bltzall: return rs64d + " < 0";
        case mips::Opcode::Bgez:
        case mips::Opcode::Bgezl:
        case mips::Opcode::Bgezal:
        case mips::Opcode::Bgezall: return rs64d + " >= 0";
        case mips::Opcode::Bc0f:
        case mips::Opcode::Bc0fl:   return "!ee.GetCop0BranchCondition()";
        case mips::Opcode::Bc0t:
        case mips::Opcode::Bc0tl:   return "ee.GetCop0BranchCondition()";
        case mips::Opcode::Bc1f:
        case mips::Opcode::Bc1fl:   return "!ee.GetFpuCond(" + std::to_string((d.rt >> 2) & 7u) + ")";
        case mips::Opcode::Bc1t:
        case mips::Opcode::Bc1tl:   return "ee.GetFpuCond(" + std::to_string((d.rt >> 2) & 7u) + ")";
        default:                    return {};
    }
}

bool LooksLikeEmbeddedDataWord(u32 raw, std::string& reason) {
    unsigned printable = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        const unsigned char c = static_cast<unsigned char>((raw >> shift) & 0xFFu);
        if ((c >= 0x20u && c <= 0x7Eu) || c == 0x09u) ++printable;
    }
    if (printable >= 3) {
        reason = "three_or_more_printable_bytes";
        return true;
    }
    const u8 b0 = static_cast<u8>(raw & 0xFFu);
    const u8 b1 = static_cast<u8>((raw >> 8) & 0xFFu);
    const u8 b2 = static_cast<u8>((raw >> 16) & 0xFFu);
    const u8 b3 = static_cast<u8>((raw >> 24) & 0xFFu);
    if (b0 == b1 && b1 == b2 && b2 == b3) {
        reason = "all_bytes_identical";
        return true;
    }
    if (b0 == b1 && b2 == b3) {
        reason = "repeated_byte_pairs";
        return true;
    }

    // Reserved/unsupported COP0 encodings are common false positives when
    // IEEE-754 constants are embedded in executable sections. Do not limit
    // this check to CO-format (rs=16): any unsupported COP0 word can have a
    // bit pattern that is also a normal finite float (e.g. 0x41800000=16.0).
    // This remains diagnostic-only: candidates are still emitted as traps and
    // are never silently removed from the generated program.
    const u8 primary_opcode = static_cast<u8>((raw >> 26) & 0x3Fu);
    if (primary_opcode == 0x10u) {
        const float value = std::bit_cast<float>(raw);
        const float magnitude = std::fabs(value);
        if (std::isfinite(value) && magnitude >= 0.01f && magnitude <= 1000000.0f) {
            reason = "plausible_ieee754_float_in_unsupported_cop0_encoding";
            return true;
        }
    }
    return false;
}

bool IsBranchAndLink(mips::Opcode op) noexcept {
    return op == mips::Opcode::Bltzal || op == mips::Opcode::Bgezal ||
           op == mips::Opcode::Bltzall || op == mips::Opcode::Bgezall;
}

}  // namespace

std::string StaticRecompiler::TranslateInstruction(const mips::DecodedInstruction& d) {
    const std::string rs = "ee.GetGprU32(" + std::to_string(d.rs) + ")";
    const std::string rt = "ee.GetGprU32(" + std::to_string(d.rt) + ")";
    const std::string rsd = "ee.GetGprI32(" + std::to_string(d.rs) + ")";
    const std::string rtd = "ee.GetGprI32(" + std::to_string(d.rt) + ")";
    const std::string rs64 = "ee.GetGprU64(" + std::to_string(d.rs) + ")";
    const std::string rt64 = "ee.GetGprU64(" + std::to_string(d.rt) + ")";
    const std::string rs64d = "ee.GetGprI64(" + std::to_string(d.rs) + ")";
    const std::string rt64d = "ee.GetGprI64(" + std::to_string(d.rt) + ")";

    switch (d.opcode) {
        case mips::Opcode::Nop:     return "/* nop */";
        case mips::Opcode::Sync:    return "/* sync */";
        case mips::Opcode::Cache:   return "/* cache (coherent host memory) */";
        case mips::Opcode::Ei:      return "ee.SetInterruptsEnabled(true);";
        case mips::Opcode::Di:      return "ee.SetInterruptsEnabled(false);";
        case mips::Opcode::Mfc0:    return GprSet(d.rt, "ee.GetCop0(" + std::to_string(d.rd) + ")");
        case mips::Opcode::Mtc0:    return "ee.SetCop0(" + std::to_string(d.rd) + ", " + rt + ");";
        case mips::Opcode::Tlbr:    return "ee.ExecTlbr();";
        case mips::Opcode::Tlbwi:   return "ee.ExecTlbwi();";
        case mips::Opcode::Tlbwr:   return "ee.ExecTlbwr();";
        case mips::Opcode::Tlbp:    return "ee.ExecTlbp();";
        case mips::Opcode::Eret:    return "ee.ExecEret(); return;";
        case mips::Opcode::Addu:    return GprSet(d.rd, rs + " + " + rt);
        case mips::Opcode::Add:     return GprSet(d.rd, "static_cast<uint32_t>(" + rsd + " + " + rtd + ")");
        case mips::Opcode::Subu:    return GprSet(d.rd, rs + " - " + rt);
        case mips::Opcode::Sub:     return GprSet(d.rd, "static_cast<uint32_t>(" + rsd + " - " + rtd + ")");
        case mips::Opcode::Dadd:
        case mips::Opcode::Daddu:   return GprSet64(d.rd, rs64 + " + " + rt64);
        case mips::Opcode::Dsub:
        case mips::Opcode::Dsubu:   return GprSet64(d.rd, rs64 + " - " + rt64);
        case mips::Opcode::And:     return GprSet64(d.rd, rs64 + " & " + rt64);
        case mips::Opcode::Or:      return GprSet64(d.rd, rs64 + " | " + rt64);
        case mips::Opcode::Xor:     return GprSet64(d.rd, rs64 + " ^ " + rt64);
        case mips::Opcode::Nor:     return GprSet64(d.rd, "~(" + rs64 + " | " + rt64 + ")");
        case mips::Opcode::Movz:    return d.rd == 0 ? "/* movz destination is $zero; no write */" : "if (" + rt64 + " == 0) { " + GprSet64(d.rd, rs64) + " }";
        case mips::Opcode::Movn:    return d.rd == 0 ? "/* movn destination is $zero; no write */" : "if (" + rt64 + " != 0) { " + GprSet64(d.rd, rs64) + " }";
        case mips::Opcode::Movci: {
            const auto cc = static_cast<unsigned>((d.rt >> 2) & 7u);
            const bool move_if_true = (d.rt & 1u) != 0;
            const std::string cond = "ee.GetFpuCond(" + std::to_string(cc) + ")";
            return d.rd == 0 ? "/* movci destination is $zero; no write */" :
                "if (" + cond + (move_if_true ? ") { " : " == false) { ") + GprSet64(d.rd, rs64) + " }";
        }
        case mips::Opcode::Tge:  return "if (" + rs64d + " >= " + rt64d + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Tgeu: return "if (" + rs64 + " >= " + rt64 + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Tlt:  return "if (" + rs64d + " < " + rt64d + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Tltu: return "if (" + rs64 + " < " + rt64 + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Teq:  return "if (" + rs64 + " == " + rt64 + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Tne:  return "if (" + rs64 + " != " + rt64 + ") ee.RaiseException(ps2sdk::ee::ExceptionCode::Trap, " + Hex32(d.pc) + ");";
        case mips::Opcode::Sll:     return GprSet(d.rd, rt + " << " + std::to_string(d.sa));
        case mips::Opcode::Srl:     return GprSet(d.rd, rt + " >> " + std::to_string(d.sa));
        case mips::Opcode::Sra:     return GprSet(d.rd, "static_cast<uint32_t>(" + rtd + " >> " + std::to_string(d.sa) + ")");
        case mips::Opcode::Sllv:    return GprSet(d.rd, rt + " << (" + rs + " & 0x1Fu)");
        case mips::Opcode::Srlv:    return GprSet(d.rd, rt + " >> (" + rs + " & 0x1Fu)");
        case mips::Opcode::Srav:    return GprSet(d.rd, "static_cast<uint32_t>(" + rtd + " >> (" + rs + " & 0x1Fu))");
        case mips::Opcode::Dsllv:   return GprSet64(d.rd, rt64 + " << (" + rs + " & 0x3Fu)");
        case mips::Opcode::Dsrlv:   return GprSet64(d.rd, rt64 + " >> (" + rs + " & 0x3Fu)");
        case mips::Opcode::Dsrav:   return GprSet64(d.rd, "static_cast<uint64_t>(" + rt64d + " >> (" + rs + " & 0x3Fu))");
        case mips::Opcode::Dsll:    return GprSet64(d.rd, rt64 + " << " + std::to_string(d.sa));
        case mips::Opcode::Dsrl:    return GprSet64(d.rd, rt64 + " >> " + std::to_string(d.sa));
        case mips::Opcode::Dsra:    return GprSet64(d.rd, "static_cast<uint64_t>(" + rt64d + " >> " + std::to_string(d.sa) + ")");
        case mips::Opcode::Dsll32:  return GprSet64(d.rd, rt64 + " << " + std::to_string(d.sa + 32));
        case mips::Opcode::Dsrl32:  return GprSet64(d.rd, rt64 + " >> " + std::to_string(d.sa + 32));
        case mips::Opcode::Dsra32:  return GprSet64(d.rd, "static_cast<uint64_t>(" + rt64d + " >> " + std::to_string(d.sa + 32) + ")");
        case mips::Opcode::Slt:     return GprSet(d.rd, "(" + rs64d + " < " + rt64d + ") ? 1u : 0u");
        case mips::Opcode::Sltu:    return GprSet(d.rd, "(" + rs64 + " < " + rt64 + ") ? 1u : 0u");
        case mips::Opcode::Mfhi:    return GprSet64(d.rd, "ee.GetHi()");
        case mips::Opcode::Mflo:    return GprSet64(d.rd, "ee.GetLo()");
        case mips::Opcode::Mthi:    return "ee.SetHi(" + rs64 + ");";
        case mips::Opcode::Mtlo:    return "ee.SetLo(" + rs64 + ");";
        case mips::Opcode::Mfsa:    return GprSet(d.rd, "ee.GetSa()");
        case mips::Opcode::Mtsa:    return "ee.ExecMtsa(" + std::to_string(d.rs) + ");";
        case mips::Opcode::Mfhi1:   return GprSet64(d.rd, "ee.GetHi1()");
        case mips::Opcode::Mflo1:   return GprSet64(d.rd, "ee.GetLo1()");
        case mips::Opcode::Mthi1:   return "ee.SetHi1(" + rs64 + ");";
        case mips::Opcode::Mtlo1:   return "ee.SetLo1(" + rs64 + ");";
        case mips::Opcode::Madd:    return "ee.ExecMadd(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.rd) + ", false);";
        case mips::Opcode::Maddu:   return "ee.ExecMadd(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.rd) + ", true);";
        case mips::Opcode::Mfc2:    return "ee.ExecMfc2(" + std::to_string(d.rt) + ", " + std::to_string(d.rd) + ", " + std::to_string(d.sa) + ");";
        case mips::Opcode::Mtc2:    return "ee.ExecMtc2(" + std::to_string(d.rt) + ", " + std::to_string(d.rd) + ", " + std::to_string(d.sa) + ");";
        case mips::Opcode::Mult:    return "ee.ExecMult(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Multu:   return "ee.ExecMultu(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Div:     return "ee.ExecDiv(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Divu:    return "ee.ExecDivu(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Dmult:   return "ee.ExecDmult(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Dmultu:  return "ee.ExecDmultu(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Ddiv:    return "ee.ExecDdiv(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Ddivu:   return "ee.ExecDdivu(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Mult1:   return "ee.ExecMult1(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Multu1:  return "ee.ExecMultu1(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Div1:    return "ee.ExecDiv1(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Divu1:   return "ee.ExecDivu1(" + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Addiu:   return GprSet(d.rt, rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")");
        case mips::Opcode::Daddiu:  return GprSet64(d.rt, rs64 + " + static_cast<uint64_t>(static_cast<int64_t>(" + std::to_string(d.imm) + "LL))");
        case mips::Opcode::Ldl:     return "ee.ExecLdl(" + std::to_string(d.rt) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Ldr:     return "ee.ExecLdr(" + std::to_string(d.rt) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Sdl:     return "ee.ExecSdl(" + std::to_string(d.rt) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Sdr:     return "ee.ExecSdr(" + std::to_string(d.rt) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Mtsab:   return "ee.ExecMtsab(" + std::to_string(d.rs) + ", " + std::to_string(d.imm) + ");";
        case mips::Opcode::Mtsah:   return "ee.ExecMtsah(" + std::to_string(d.rs) + ", " + std::to_string(d.imm) + ");";
        case mips::Opcode::Qmfc2:   return "ee.ExecQmfc2(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Qmtc2:   return "ee.ExecQmtc2(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Cfc2:    return "ee.ExecCfc2(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Ctc2:    return "ee.ExecCtc2(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Lqc2:    return "ee.ExecLqc2(" + std::to_string(d.ft) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Sqc2:    return "ee.ExecSqc2(" + std::to_string(d.ft) + ", " + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "));";
        case mips::Opcode::Vnop:    return "/* vnop */";
        case mips::Opcode::Vwaitq:  return "/* vwaitq (Q reg ready synchronously) */";
        case mips::Opcode::Vadd:    return "ee.ExecVu0MacroVec(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 0);";
        case mips::Opcode::Vsub:    return "ee.ExecVu0MacroVec(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 1);";
        case mips::Opcode::Vmul:    return "ee.ExecVu0MacroVec(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 2);";
        case mips::Opcode::Vmax:    return "ee.ExecVu0MacroVec(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 3);";
        case mips::Opcode::Vmin:    return "ee.ExecVu0MacroVec(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 4);";
        case mips::Opcode::VaddBc:  return "ee.ExecVu0MacroBc(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 0, " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::VsubBc:  return "ee.ExecVu0MacroBc(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 1, " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::VmulBc:   return "ee.ExecVu0MacroBc(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 2, " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::VmulaBc:  return "ee.ExecVu0MacroAccBc(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 0, " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::VmaddBc:  return "ee.ExecVu0MacroMaddBc(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::VmaddaBc: return "ee.ExecVu0MacroAccBc(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ", 1, " + std::to_string(d.raw & 0x3u) + ");";
        case mips::Opcode::Vmulq:    return "ee.ExecVu0MacroQOp(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.rs & 0xFu) + ", 1);";
        case mips::Opcode::Vaddq:    return "ee.ExecVu0MacroQOp(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.rs & 0xFu) + ", 0);";
        case mips::Opcode::Vopmula:  return "ee.ExecVu0MacroOpMula(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ");";
        case mips::Opcode::Vopmum:   return "ee.ExecVu0MacroOpMum(" + std::to_string(d.fd) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string(d.rs & 0xFu) + ");";
        case mips::Opcode::Vabs:     return "ee.ExecVu0MacroUnary(" + std::to_string(d.ft) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.rs & 0xFu) + ", 0);";
        case mips::Opcode::Vftoi0:   return "ee.ExecVu0MacroUnary(" + std::to_string(d.ft) + ", " + std::to_string(d.fs) + ", " + std::to_string(d.rs & 0xFu) + ", 1);";
        case mips::Opcode::Vdiv:     return "ee.ExecVu0MacroQ(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string((d.raw >> 21) & 3u) + ", " + std::to_string((d.raw >> 23) & 3u) + ", 0);";
        case mips::Opcode::Vsqrt:    return "ee.ExecVu0MacroQ(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string((d.raw >> 21) & 3u) + ", " + std::to_string((d.raw >> 23) & 3u) + ", 1);";
        case mips::Opcode::Vrsqrt:   return "ee.ExecVu0MacroQ(" + std::to_string(d.fs) + ", " + std::to_string(d.ft) + ", " + std::to_string((d.raw >> 21) & 3u) + ", " + std::to_string((d.raw >> 23) & 3u) + ", 2);";
        case mips::Opcode::Addi:    return GprSet(d.rt, "static_cast<uint32_t>(" + rsd + " + " + std::to_string(d.imm) + ")");
        case mips::Opcode::Slti:    return GprSet(d.rt, "(" + rs64d + " < " + std::to_string(d.imm) + "LL) ? 1u : 0u");
        case mips::Opcode::Sltiu:   return d.imm == 0 ? GprSet(d.rt, "0u") : GprSet(d.rt, "(" + rs64 + " < static_cast<uint64_t>(" + std::to_string(d.imm) + "LL)) ? 1u : 0u");
        case mips::Opcode::Andi:    return GprSet64(d.rt, rs64 + " & " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Ori:     return GprSet64(d.rt, rs64 + " | " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Xori:    return GprSet64(d.rt, rs64 + " ^ " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Lui:     return GprSet(d.rt, std::to_string(static_cast<u32>(d.uimm) << 16) + "u");
        case mips::Opcode::Lb:      return GprSet(d.rt, "static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(ee.Read8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))))");
        case mips::Opcode::Lbu:     return GprSet(d.rt, "static_cast<uint32_t>(ee.Read8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))");
        case mips::Opcode::Lh:      return GprSet(d.rt, "static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(ee.Read16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))))");
        case mips::Opcode::Lhu:     return GprSet(d.rt, "static_cast<uint32_t>(ee.Read16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))");
        case mips::Opcode::Lw:      return GprSet(d.rt, "ee.Read32(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "))");
        case mips::Opcode::Lwu:     return GprSet64(d.rt, "static_cast<uint64_t>(ee.Read32(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))");
        case mips::Opcode::Ld:      return GprSet64(d.rt, "ee.Read64(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "))");
        case mips::Opcode::Lq:      return "ee.SetGpr128(" + std::to_string(d.rt) + ", ee.Read128(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")));";
        case mips::Opcode::Sb:      return "ee.Write8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), static_cast<uint8_t>(" + rt + "));";
        case mips::Opcode::Sh:      return "ee.Write16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), static_cast<uint16_t>(" + rt + "));";
        case mips::Opcode::Sw:      return "ee.Write32(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), " + rt + ");";
        case mips::Opcode::Sd:      return "ee.Write64(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), " + rt64 + ");";
        case mips::Opcode::Sq:      return "ee.Write128(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), ee.GetGpr128(" + std::to_string(d.rt) + "));";
        case mips::Opcode::Lwl:
        case mips::Opcode::Lwr:
        case mips::Opcode::Swl:
        case mips::Opcode::Swr:
        case mips::Opcode::Lwc1:
        case mips::Opcode::Swc1:
        case mips::Opcode::CvtSW:
        case mips::Opcode::CvtWS:
            return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::AddS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") + ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::SubS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") - ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MulS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::DivS:    return "if (ee.GetFpr(" + std::to_string(d.ft) + ") != 0.0f) ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") / ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::AbsS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", std::fabs(ee.GetFpr(" + std::to_string(d.fs) + ")));";
        case mips::Opcode::NegS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", -ee.GetFpr(" + std::to_string(d.fs) + "));";
        case mips::Opcode::SqrtS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", std::sqrt(ee.GetFpr(" + std::to_string(d.ft) + ")));";
        case mips::Opcode::MovS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + "));";
        case mips::Opcode::AddaS:   return "ee.SetFpuAcc(ee.GetFpr(" + std::to_string(d.fs) + ") + ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::SubaS:   return "ee.SetFpuAcc(ee.GetFpr(" + std::to_string(d.fs) + ") - ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MulaS:   return "ee.SetFpuAcc(ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MaddS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpuAcc() + ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MsubS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpuAcc() - ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MaddaS:  return "ee.SetFpuAcc(ee.GetFpuAcc() + ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MsubaS:  return "ee.SetFpuAcc(ee.GetFpuAcc() - ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MaxS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") > ee.GetFpr(" + std::to_string(d.ft) + ") ? ee.GetFpr(" + std::to_string(d.fs) + ") : ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MinS:    return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") < ee.GetFpr(" + std::to_string(d.ft) + ") ? ee.GetFpr(" + std::to_string(d.fs) + ") : ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::CEqS:    return "ee.SetFpuCond(ee.GetFpr(" + std::to_string(d.fs) + ") == ee.GetFpr(" + std::to_string(d.ft) + "), " + std::to_string((d.raw >> 8) & 7u) + ");";
        case mips::Opcode::CLtS:    return "ee.SetFpuCond(ee.GetFpr(" + std::to_string(d.fs) + ") < ee.GetFpr(" + std::to_string(d.ft) + "), " + std::to_string((d.raw >> 8) & 7u) + ");";
        case mips::Opcode::CLeS:    return "ee.SetFpuCond(ee.GetFpr(" + std::to_string(d.fs) + ") <= ee.GetFpr(" + std::to_string(d.ft) + "), " + std::to_string((d.raw >> 8) & 7u) + ");";
        case mips::Opcode::Ctc1:    return "ee.SetCop1Ctrl(" + std::to_string(d.fs) + ", " + rt + ");";
        case mips::Opcode::Cfc1:    return GprSet(d.rt, "ee.GetCop1Ctrl(" + std::to_string(d.fs) + ")");
        case mips::Opcode::Mtc1:    return "ee.ExecMtc1(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Mfc1:    return "ee.ExecMfc1(" + std::to_string(d.rt) + ", " + std::to_string(d.fs) + ");";
        case mips::Opcode::Paddb:   return "ee.ExecMmiPaddb(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Paddh:   return "ee.ExecMmiPaddh(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Paddw:   return "ee.ExecMmiPaddw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Padduw:  return "ee.ExecMmiPadduw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psubb:   return "ee.ExecMmiPsubb(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psubh:   return "ee.ExecMmiPsubh(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psubw:   return "ee.ExecMmiPsubw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psubuw:  return "ee.ExecMmiPsubuw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pmaxw:   return "ee.ExecMmiPmaxw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pminw:   return "ee.ExecMmiPminw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pand:    return "ee.ExecMmiPand(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Por:     return "ee.ExecMmiPor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pxor:    return "ee.ExecMmiPxor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pnor:    return "ee.ExecMmiPnor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pcpyld:  return "ee.ExecMmiPcpyld(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pcpyud:  return "ee.ExecMmiPcpyud(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pcpyh:   return "ee.ExecMmiPcpyh(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pcgtw:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 0);";
        case mips::Opcode::Pcgth:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 1);";
        case mips::Opcode::Pcgtb:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 2);";
        case mips::Opcode::Pceqw:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 3);";
        case mips::Opcode::Pceqh:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 4);";
        case mips::Opcode::Pceqb:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 5);";
        case mips::Opcode::Pmaxh:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 6);";
        case mips::Opcode::Pminh:   return "ee.ExecMmiCmp(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 7);";
        case mips::Opcode::Paddsw:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 0);";
        case mips::Opcode::Psubsw:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 1);";
        case mips::Opcode::Paddsh:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 2);";
        case mips::Opcode::Psubsh:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 3);";
        case mips::Opcode::Paddsb:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 4);";
        case mips::Opcode::Psubsb:  return "ee.ExecMmiSat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 5);";
        case mips::Opcode::Padduh:  return "ee.ExecMmiUsat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 0);";
        case mips::Opcode::Psubuh:  return "ee.ExecMmiUsat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 1);";
        case mips::Opcode::Paddub:  return "ee.ExecMmiUsat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 2);";
        case mips::Opcode::Psubub:  return "ee.ExecMmiUsat(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 3);";
        case mips::Opcode::Pextlw:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 0);";
        case mips::Opcode::Pextlh:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 1);";
        case mips::Opcode::Pextlb:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 2);";
        case mips::Opcode::Pextuw:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 3);";
        case mips::Opcode::Pextuh:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 4);";
        case mips::Opcode::Pextub:  return "ee.ExecMmiExt(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 5);";
        case mips::Opcode::Ppacw:   return "ee.ExecMmiPac(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 0);";
        case mips::Opcode::Ppach:   return "ee.ExecMmiPac(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 1);";
        case mips::Opcode::Ppacb:   return "ee.ExecMmiPac(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ", 2);";
        case mips::Opcode::Qfsrv:   return "ee.ExecMmiQfsrv(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psllh:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 0);";
        case mips::Opcode::Psrlh:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 1);";
        case mips::Opcode::Psrah:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 2);";
        case mips::Opcode::Psllw:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 3);";
        case mips::Opcode::Psrlw:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 4);";
        case mips::Opcode::Psraw:   return "ee.ExecMmiShift(" + std::to_string(d.rd) + ", " + std::to_string(d.rt) + ", " + std::to_string(d.sa) + ", 5);";
        // These MMI opcodes have interpreter semantics but no dedicated native
        // emitter yet. Route them through the exact decoded instruction instead
        // of emitting HandleUnsupported (or silently dropping their effects).
        case mips::Opcode::Pabsw:
        case mips::Opcode::Pabsh:
        case mips::Opcode::Padsbh:
        case mips::Opcode::Pext5:
        case mips::Opcode::Ppac5:
        case mips::Opcode::Plzcw:
        case mips::Opcode::Psllvw:
        case mips::Opcode::Psrlvw:
        case mips::Opcode::Psravw:
        case mips::Opcode::Pexeh:
        case mips::Opcode::PrevH:
        case mips::Opcode::Pexew:
        case mips::Opcode::Prot3w:
        case mips::Opcode::Pinteh:
        case mips::Opcode::Pinth:
        case mips::Opcode::Pmfhi:
        case mips::Opcode::Pmflo:
        case mips::Opcode::Pmfhl:
        case mips::Opcode::Pmthl:
        case mips::Opcode::Pmthi:
        case mips::Opcode::Pmtlo:
        case mips::Opcode::Pexch:
        case mips::Opcode::Pexcw:
        // The interpreter already implements the complete two-pipeline
        // multiply/divide family. Keep static recompilation semantically
        // correct by routing these decoded instructions through that same
        // implementation until dedicated emitters are added.
        case mips::Opcode::Pmaddw:
        case mips::Opcode::Pmsubw:
        case mips::Opcode::Pmultw:
        case mips::Opcode::Pdivw:
        case mips::Opcode::Pmaddh:
        case mips::Opcode::Phmadh:
        case mips::Opcode::Pmsubh:
        case mips::Opcode::Phmsbh:
        case mips::Opcode::Pmulth:
        case mips::Opcode::Pdivbw:
        case mips::Opcode::Pmadduw:
        case mips::Opcode::Pmultuw:
        case mips::Opcode::Pdivuw:
            return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Syscall: return "ee.HandleSyscall(" + Hex32(d.pc) + ");";
        case mips::Opcode::Break:   return "ee.HandleBreak(" + Hex32(d.pc) + ");";
        default:
            return "ee.HandleUnsupported(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
    }
}

Result<RecompileOutput> StaticRecompiler::RecompileBuffer(
    std::span<const u8> elf_bytes,
    const elf::ElfAnalysisResult& analysis,
    RecompileOptions options) {
    if (!analysis.valid_ps2_elf) {
        return Result<RecompileOutput>::Err(
            ErrorCode::ValidationFailed, "Cannot recompile invalid PS2 ELF", analysis.source_path);
    }

    RecompileOutput out;
    out.excluded_data_regions = analysis.excluded_data_regions.size();
    out.excluded_data_bytes = analysis.excluded_data_bytes;
    std::ostringstream cpp;
    cpp << "// Auto-generated by PS2 ELF Recomp SDK Static Recompiler v0.19.13\n";
    cpp << "// Source: " << analysis.source_path << "\n";
    cpp << "#include \"ps2sdk/ee/ee_runtime.hpp\"\n";
    cpp << "#include <cmath>\n\n";
    cpp << "namespace ps2_game {\n\n";

    std::vector<std::pair<GuestAddress, std::string>> emitted_functions;
    std::unordered_set<std::string> emitted_names;

    for (const auto& reg : analysis.executable_regions) {
        const auto insns_res = elf::ElfAnalyzer::ExtractInstructions(elf_bytes, reg);
        if (!insns_res.Ok()) {
            return Result<RecompileOutput>::Err(
                insns_res.GetError().code, insns_res.GetError().message, reg.source_name);
        }

        std::vector<mips::DecodedInstruction> decoded;
        decoded.reserve(insns_res.Value().size());
        for (const auto& iw : insns_res.Value()) {
            decoded.push_back(mips::R5900Decoder::Decode(iw.vaddr, iw.raw));
        }

        std::unordered_map<GuestAddress, std::string> sym_hints;
        for (const auto& sym : analysis.symbols) {
            if (!sym.name.empty() && sym.value != 0) {
                sym_hints[sym.value] = sym.name;
            }
        }
        const auto db = analysis::FunctionAnalyzer::Analyze(analysis.header.entry, decoded, sym_hints);
        // Candidates with strong embedded-data evidence are retained as address
        // boundaries by FunctionAnalyzer, but they are not native functions and
        // must not be decoded/emitted as executable code.
        out.functions_analyzed += static_cast<std::size_t>(std::count_if(
            db.functions.begin(), db.functions.end(),
            [](const analysis::FunctionInfo& fn) { return !fn.suspected_embedded_data; }));

        // Emit one independently callable C++ function for every discovered guest
        // function. The previous implementation emitted one wrapper for an entire
        // executable region, despite reporting thousands of analyzed functions.
        for (const auto& fn : db.functions) {
            if (fn.suspected_embedded_data) {
                ++out.excluded_data_function_count;
                out.excluded_data_functions.push_back({
                    fn.start_pc, fn.end_pc,
                    "post_return_candidate_without_stack_frame_and_with_padding_or_unsupported_word_evidence"});
                continue;
            }
            std::vector<mips::DecodedInstruction> fn_instructions;
            for (const auto& insn : decoded) {
                if (insn.pc >= fn.start_pc && insn.pc < fn.end_pc) {
                    fn_instructions.push_back(insn);
                }
            }
            if (fn_instructions.empty()) continue;

            out.function_starts_from_entry_point += fn.from_entry_point ? 1u : 0u;
            out.function_starts_from_region_start += fn.from_region_start ? 1u : 0u;
            out.function_starts_from_direct_call += fn.from_direct_call ? 1u : 0u;
            out.function_starts_from_post_return_heuristic += fn.from_post_return_heuristic ? 1u : 0u;
            out.function_starts_from_symbol += fn.from_symbol ? 1u : 0u;

            const auto cfg = analysis::CfgBuilder::Build(fn.start_pc, fn_instructions);
            // Compute static CFG reachability per function. This is diagnostic
            // provenance only: indirect dispatch and jump tables can make a block
            // reachable at runtime even when no static edge is available.
            std::unordered_map<GuestAddress, const analysis::BasicBlock*> block_by_pc;
            for (const auto& block : cfg.blocks) block_by_pc.emplace(block.start_pc, &block);
            std::unordered_set<GuestAddress> reachable_blocks;
            std::queue<GuestAddress> pending_blocks;
            if (block_by_pc.count(fn.start_pc) != 0) {
                reachable_blocks.insert(fn.start_pc);
                pending_blocks.push(fn.start_pc);
            }
            while (!pending_blocks.empty()) {
                const GuestAddress current_pc = pending_blocks.front();
                pending_blocks.pop();
                const auto it = block_by_pc.find(current_pc);
                if (it == block_by_pc.end()) continue;
                for (const GuestAddress successor : it->second->successors) {
                    if (block_by_pc.count(successor) != 0 && reachable_blocks.insert(successor).second) {
                        pending_blocks.push(successor);
                    }
                }
            }
            auto ir_mod = ir::IrBuilder::Build(fn.name, cfg);
            const auto opt_stats = ir::IrBuilder::Optimize(ir_mod, options.opt_level);
            out.ir_instruction_count += ir_mod.TotalInstructions();
            out.ir_opts_applied += opt_stats.total_optimizations;
            out.ir_opt_stats.dead_zero_writes_removed += opt_stats.dead_zero_writes_removed;
            out.ir_opt_stats.redundant_moves_removed += opt_stats.redundant_moves_removed;
            out.ir_opt_stats.nops_removed += opt_stats.nops_removed;
            out.ir_opt_stats.constants_folded += opt_stats.constants_folded;
            out.ir_opt_stats.total_optimizations += opt_stats.total_optimizations;
        std::set<GuestAddress> local_labels;
        for (const auto& bb : cfg.blocks) {
            local_labels.insert(bb.start_pc);
        }
        std::set<GuestAddress> used_labels;
        for (const auto& bb : cfg.blocks) {
            for (const auto& insn : bb.instructions) {
                // Emit labels only for targets that the code generator will
                // actually reference with a local goto. Unsupported branch
                // encodings are emitted as traps and must not create orphan
                // labels (which break generated projects under -Werror).
                const bool emits_local_goto = insn.opcode == mips::Opcode::J ||
                    (!BranchCondition(insn).empty() && insn.opcode != mips::Opcode::Eret);
                if (insn.is_branch && emits_local_goto &&
                    insn.opcode != mips::Opcode::Jal && insn.opcode != mips::Opcode::Jr &&
                    insn.opcode != mips::Opcode::Jalr && local_labels.count(insn.target) > 0) {
                    used_labels.insert(insn.target);
                }
            }
        }

            std::string emitted_name = fn.name;
            for (char& ch : emitted_name) {
                const unsigned char uch = static_cast<unsigned char>(ch);
                if (!((uch >= 'a' && uch <= 'z') || (uch >= 'A' && uch <= 'Z') ||
                      (uch >= '0' && uch <= '9') || uch == '_')) ch = '_';
            }
            if (emitted_name.empty() || (emitted_name.front() >= '0' && emitted_name.front() <= '9')) {
                emitted_name = "func_" + emitted_name;
            }
            if (!emitted_names.insert(emitted_name).second) {
                std::ostringstream unique_name;
                unique_name << emitted_name << "_" << std::hex << fn.start_pc;
                emitted_name = unique_name.str();
                emitted_names.insert(emitted_name);
            }
            cpp << "void " << emitted_name << "([[maybe_unused]] ps2sdk::ee::EeRuntime& ee) {\n";
            // Some malformed/over-approximated CFG edges can mark a block as a
            // local target even when its originating instruction is emitted as
            // an unsupported trap. Keep those labels warning-clean without
            // changing runtime control flow by placing compile-time-dead goto
            // references to every emitted local label.
            for (const GuestAddress label_pc : used_labels) {
                cpp << "  if (false) goto L_" << std::hex << label_pc << std::dec << ";\n";
            }

            for (std::size_t bb_idx = 0; bb_idx < cfg.blocks.size(); ++bb_idx) {
            const auto& bb = cfg.blocks[bb_idx];
            cpp << "  // BasicBlock [" << Hex32(bb.start_pc) << ", " << Hex32(bb.end_pc) << ")\n";
            if (used_labels.count(bb.start_pc) > 0) {
                cpp << "L_" << std::hex << bb.start_pc << std::dec << ":\n";
            }
            for (std::size_t i = 0; i < bb.instructions.size(); ++i) {
                const auto& d = bb.instructions[i];
                cpp << "  // " << Hex32(d.pc) << ": " << mips::R5900Decoder::Disassemble(d) << "\n";

                if (d.is_branch) {
                    const bool has_ds = d.has_delay_slot && (i + 1 < bb.instructions.size());
                    const std::string ds_stmt = has_ds ? TranslateInstruction(bb.instructions[i + 1]) : "";
                    const std::string cond = BranchCondition(d);
                    const bool has_local_target = local_labels.count(d.target) > 0;

                    auto emit_target_jump = [&](const char* indent) {
                        if (has_local_target) {
                            cpp << indent << "goto L_" << std::hex << d.target << std::dec << ";\n";
                        } else {
                            cpp << indent << "ee.DispatchCall(" << Hex32(d.target) << ");\n"
                                << indent << "return;\n";
                        }
                    };

                    if (d.opcode == mips::Opcode::Eret) {
                        cpp << "  ee.ExecEret();\n";
                        cpp << "  return;\n";
                    } else if (d.is_branch_likely && !cond.empty()) {
                        // MIPS branch-likely: evaluate condition, execute delay slot ONLY if taken
                        cpp << "  if (" << cond << ") {\n";
                        if (IsBranchAndLink(d.opcode)) {
                            cpp << "    ee.SetGprU32(31, " << Hex32(d.pc + 8) << ");\n";
                        }
                        if (has_ds) cpp << "    " << ds_stmt << " // branch-likely delay slot\n";
                        emit_target_jump("    ");
                        cpp << "  }\n";
                    } else if (!cond.empty()) {
                        // CRITICAL: evaluate branch condition BEFORE delay slot modifies registers
                        cpp << "  {\n";
                        cpp << "    const bool _br_take = (" << cond << ");\n";
                        if (IsBranchAndLink(d.opcode)) {
                            cpp << "    ee.SetGprU32(31, " << Hex32(d.pc + 8) << ");\n";
                        }
                        if (has_ds) {
                            cpp << "    " << ds_stmt << " // delay slot\n";
                        }
                        cpp << "    if (_br_take) {\n";
                        emit_target_jump("      ");
                        cpp << "    }\n";
                        cpp << "  }\n";
                    } else if (d.opcode == mips::Opcode::Jr && d.is_return) {
                        if (has_ds) cpp << "  " << ds_stmt << " // delay slot\n";
                        cpp << "  return;\n";
                    } else if (d.opcode == mips::Opcode::Jr) {
                        cpp << "  {\n";
                        cpp << "    const uint32_t _jr_tgt = ee.GetGprU32(" << std::to_string(d.rs) << ");\n";
                        if (has_ds) cpp << "    " << ds_stmt << " // delay slot\n";
                        cpp << "    ee.DispatchCall(_jr_tgt);\n";
                        cpp << "    return;\n";
                        cpp << "  }\n";
                    } else if (d.opcode == mips::Opcode::Jalr) {
                        cpp << "  {\n";
                        cpp << "    const uint32_t _jalr_tgt = ee.GetGprU32(" << std::to_string(d.rs) << ");\n";
                        cpp << "    ee.SetGprU32(" << std::to_string(d.rd) << ", " << Hex32(d.pc + 8) << ");\n";
                        if (has_ds) cpp << "    " << ds_stmt << " // delay slot\n";
                        cpp << "    ee.DispatchCall(_jalr_tgt);\n";
                        cpp << "  }\n";
                    } else if (d.opcode == mips::Opcode::Jal) {
                        cpp << "  ee.SetGprU32(31, " << Hex32(d.pc + 8) << ");\n";
                        if (has_ds) cpp << "  " << ds_stmt << " // delay slot\n";
                        cpp << "  ee.DispatchCall(" << Hex32(d.target) << ");\n";
                    } else if (d.opcode == mips::Opcode::J) {
                        if (has_ds) cpp << "  " << ds_stmt << " // delay slot\n";
                        emit_target_jump("  ");
                    } else {
                        cpp << "  ee.HandleUnsupported(" << Hex32(d.pc) << ", " << Hex32(d.raw) << ");\n";
                        std::string fn_name;
                        for (const auto& sym : analysis.symbols) {
                            if (sym.value != 0 && d.pc >= sym.value && d.pc < sym.value + sym.size) {
                                fn_name = sym.name;
                                break;
                            }
                        }
                        if (fn_name.empty()) fn_name = fn.name;
                        if (fn_name.empty()) fn_name = fn.name;
                    if (reg.confidence == elf::CodeConfidence::ConfirmedCode) ++out.confirmed_unsupported;
                        else if (reg.confidence == elf::CodeConfidence::ProbableCode) ++out.probable_unsupported;
                        else ++out.unknown_unsupported;
                        std::string data_reason;
                        out.unsupported_report.push_back({
                            d.pc, d.raw, d.primary_opcode,
                            std::string(mips::CategoryToString(d.category)),
                            d.note.empty() ? "Branch codegen unsupported" : d.note,
                            reg.confidence, reg.source_name, fn_name, 1,
                            reachable_blocks.count(bb.start_pc) != 0,
                            LooksLikeEmbeddedDataWord(d.raw, data_reason), data_reason});
                        ++out.unsupported_instructions;
                    }
                    if (d.has_delay_slot && has_ds) {
                        ++out.translated_instructions;  // count delay slot instruction
                        ++i;
                    }
                    ++out.translated_instructions;
                    continue;
                }

                if (!d.is_supported) {
                    ++out.unsupported_instructions;
                    std::string fn_name;
                    for (const auto& sym : analysis.symbols) {
                        if (sym.value != 0 && d.pc >= sym.value && d.pc < sym.value + sym.size) {
                            fn_name = sym.name;
                            break;
                        }
                    }
                    if (fn_name.empty()) fn_name = fn.name;
                    if (reg.confidence == elf::CodeConfidence::ConfirmedCode) ++out.confirmed_unsupported;
                    else if (reg.confidence == elf::CodeConfidence::ProbableCode) ++out.probable_unsupported;
                    else ++out.unknown_unsupported;
                    std::string data_reason;
                    out.unsupported_report.push_back({
                        d.pc, d.raw, d.primary_opcode,
                        std::string(mips::CategoryToString(d.category)),
                        d.note.empty() ? "Unsupported instruction" : d.note,
                        reg.confidence, reg.source_name, fn_name, 1,
                        reachable_blocks.count(bb.start_pc) != 0,
                            LooksLikeEmbeddedDataWord(d.raw, data_reason), data_reason});
                } else {
                    ++out.translated_instructions;
                }
                if (options.opt_level == ir::OptLevel::O2 && !ir_mod.functions.empty()) {
                    const auto& ir_bb = ir_mod.functions.front().blocks[bb_idx];
                    if (i < ir_bb.instrs.size() && ir_bb.instrs[i].has_folded_const &&
                        ir_bb.instrs[i].writes_gpr && ir_bb.instrs[i].dst > 0) {
                        cpp << "  ee.SetGprU32(" << std::to_string(ir_bb.instrs[i].dst) << ", "
                            << Hex32(ir_bb.instrs[i].folded_u32) << "u); // "
                            << ir_bb.instrs[i].opt_note << "\n";
                        continue;
                    }
                    if (i < ir_bb.instrs.size() && ir_bb.instrs[i].dead) {
                        cpp << "  /* " << ir_bb.instrs[i].opt_note << " */\n";
                        continue;
                    }
                }
                cpp << "  " << TranslateInstruction(d) << "\n";
            }
        }
            cpp << "}\n\n";
            emitted_functions.emplace_back(fn.start_pc, emitted_name);
            ++out.function_count;
        }
    }

    // Generated functions are only useful to the runtime if every guest entry
    // point is registered with EeRuntime's dispatcher. Keep this table in the
    // same translation unit so it cannot drift from the emitted function set.
    cpp << "inline void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee) {\n";
    for (const auto& [guest_pc, function_name] : emitted_functions) {
        cpp << "  ee.RegisterFunction(" << Hex32(guest_pc) << ", " << function_name << ");\n";
    }
    cpp << "}\n\n";

    cpp << "}  // namespace ps2_game\n";
    out.cpp_source = cpp.str();
    return out;
}

}  // namespace ps2sdk::recompiler
