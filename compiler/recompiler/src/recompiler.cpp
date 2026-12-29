#include "ps2sdk/recompiler/recompiler.hpp"

#include "ps2sdk/analysis/cfg.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <iomanip>
#include <sstream>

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
    const std::string rs = "ee.GetGprU32(" + std::to_string(d.rs) + ")";
    const std::string rt = "ee.GetGprU32(" + std::to_string(d.rt) + ")";
    const std::string rsd = "ee.GetGprI32(" + std::to_string(d.rs) + ")";
    switch (d.opcode) {
        case mips::Opcode::Beq:
        case mips::Opcode::Beql:  return rs + " == " + rt;
        case mips::Opcode::Bne:
        case mips::Opcode::Bnel:  return rs + " != " + rt;
        case mips::Opcode::Blez:
        case mips::Opcode::Blezl: return rsd + " <= 0";
        case mips::Opcode::Bgtz:
        case mips::Opcode::Bgtzl: return rsd + " > 0";
        case mips::Opcode::Bltz:  return rsd + " < 0";
        case mips::Opcode::Bgez:  return rsd + " >= 0";
        default:                  return {};
    }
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
        case mips::Opcode::Nop:    return "/* nop */";
        case mips::Opcode::Sync:   return "/* sync */";
        case mips::Opcode::Ei:     return "ee.SetInterruptsEnabled(true);";
        case mips::Opcode::Di:     return "ee.SetInterruptsEnabled(false);";
        case mips::Opcode::Addu:   return GprSet(d.rd, rs + " + " + rt);
        case mips::Opcode::Add:    return GprSet(d.rd, "static_cast<uint32_t>(" + rsd + " + " + rtd + ")");
        case mips::Opcode::Subu:   return GprSet(d.rd, rs + " - " + rt);
        case mips::Opcode::Sub:    return GprSet(d.rd, "static_cast<uint32_t>(" + rsd + " - " + rtd + ")");
        case mips::Opcode::Dadd:
        case mips::Opcode::Daddu:  return GprSet64(d.rd, rs64 + " + " + rt64);
        case mips::Opcode::Dsub:
        case mips::Opcode::Dsubu:  return GprSet64(d.rd, rs64 + " - " + rt64);
        case mips::Opcode::And:    return GprSet64(d.rd, rs64 + " & " + rt64);
        case mips::Opcode::Or:     return GprSet64(d.rd, rs64 + " | " + rt64);
        case mips::Opcode::Xor:    return GprSet64(d.rd, rs64 + " ^ " + rt64);
        case mips::Opcode::Nor:    return GprSet64(d.rd, "~(" + rs64 + " | " + rt64 + ")");
        case mips::Opcode::Sll:    return GprSet(d.rd, rt + " << " + std::to_string(d.sa));
        case mips::Opcode::Srl:    return GprSet(d.rd, rt + " >> " + std::to_string(d.sa));
        case mips::Opcode::Sra:    return GprSet(d.rd, "static_cast<uint32_t>(" + rtd + " >> " + std::to_string(d.sa) + ")");
        case mips::Opcode::Dsll:   return GprSet64(d.rd, rt64 + " << " + std::to_string(d.sa));
        case mips::Opcode::Dsrl:   return GprSet64(d.rd, rt64 + " >> " + std::to_string(d.sa));
        case mips::Opcode::Dsra:   return GprSet64(d.rd, "static_cast<uint64_t>(" + rt64d + " >> " + std::to_string(d.sa) + ")");
        case mips::Opcode::Dsll32: return GprSet64(d.rd, rt64 + " << " + std::to_string(d.sa + 32));
        case mips::Opcode::Dsrl32: return GprSet64(d.rd, rt64 + " >> " + std::to_string(d.sa + 32));
        case mips::Opcode::Dsra32: return GprSet64(d.rd, "static_cast<uint64_t>(" + rt64d + " >> " + std::to_string(d.sa + 32) + ")");
        case mips::Opcode::Slt:    return GprSet(d.rd, "(" + rs64d + " < " + rt64d + ") ? 1u : 0u");
        case mips::Opcode::Sltu:   return GprSet(d.rd, "(" + rs64 + " < " + rt64 + ") ? 1u : 0u");
        case mips::Opcode::Mfhi:   return GprSet(d.rd, "static_cast<uint32_t>(ee.GetHi())");
        case mips::Opcode::Mflo:   return GprSet(d.rd, "static_cast<uint32_t>(ee.GetLo())");
        case mips::Opcode::Mthi:   return "ee.SetHi(" + rs64 + ");";
        case mips::Opcode::Mtlo:   return "ee.SetLo(" + rs64 + ");";
        case mips::Opcode::Mult:   return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Multu:  return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Div:    return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Divu:   return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Addiu:  return GprSet(d.rt, rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")");
        case mips::Opcode::Addi:   return GprSet(d.rt, "static_cast<uint32_t>(" + rsd + " + " + std::to_string(d.imm) + ")");
        case mips::Opcode::Slti:   return GprSet(d.rt, "(" + rs64d + " < " + std::to_string(d.imm) + "LL) ? 1u : 0u");
        case mips::Opcode::Sltiu:  return GprSet(d.rt, "(" + rs64 + " < static_cast<uint64_t>(" + std::to_string(d.imm) + "LL)) ? 1u : 0u");
        case mips::Opcode::Andi:   return GprSet64(d.rt, rs64 + " & " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Ori:    return GprSet64(d.rt, rs64 + " | " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Xori:   return GprSet64(d.rt, rs64 + " ^ " + std::to_string(d.uimm) + "ull");
        case mips::Opcode::Lui:    return GprSet(d.rt, std::to_string(static_cast<u32>(d.uimm) << 16) + "u");
        case mips::Opcode::Lb:     return GprSet(d.rt, "static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(ee.Read8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))))");
        case mips::Opcode::Lbu:    return GprSet(d.rt, "static_cast<uint32_t>(ee.Read8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))");
        case mips::Opcode::Lh:     return GprSet(d.rt, "static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(ee.Read16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))))");
        case mips::Opcode::Lhu:    return GprSet(d.rt, "static_cast<uint32_t>(ee.Read16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")))");
        case mips::Opcode::Lw:     return GprSet(d.rt, "ee.Read32(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "))");
        case mips::Opcode::Ld:     return GprSet64(d.rt, "ee.Read64(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "))");
        case mips::Opcode::Lq:     return "ee.SetGpr128(" + std::to_string(d.rt) + ", ee.Read128(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + ")));";
        case mips::Opcode::Sb:     return "ee.Write8(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), static_cast<uint8_t>(" + rt + "));";
        case mips::Opcode::Sh:     return "ee.Write16(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), static_cast<uint16_t>(" + rt + "));";
        case mips::Opcode::Sw:     return "ee.Write32(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), " + rt + ");";
        case mips::Opcode::Sd:     return "ee.Write64(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), " + rt64 + ");";
        case mips::Opcode::Sq:     return "ee.Write128(" + rs + " + static_cast<uint32_t>(" + std::to_string(d.imm) + "), ee.GetGpr128(" + std::to_string(d.rt) + "));";
        case mips::Opcode::AddS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") + ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::SubS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") - ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MulS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") * ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::DivS:   return "if (ee.GetFpr(" + std::to_string(d.ft) + ") != 0.0f) ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + ") / ee.GetFpr(" + std::to_string(d.ft) + "));";
        case mips::Opcode::MovS:   return "ee.SetFpr(" + std::to_string(d.fd) + ", ee.GetFpr(" + std::to_string(d.fs) + "));";
        case mips::Opcode::Ctc1:   return "ee.SetCop1Ctrl(" + std::to_string(d.fs) + ", " + rt + ");";
        case mips::Opcode::Cfc1:   return GprSet(d.rt, "ee.GetCop1Ctrl(" + std::to_string(d.fs) + ")");
        case mips::Opcode::Mtc1:   return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Mfc1:   return "ee.StepInterpreter(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
        case mips::Opcode::Paddw:  return "ee.ExecMmiPaddw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Padduw: return "ee.ExecMmiPadduw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Psubw:  return "ee.ExecMmiPsubw(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pand:   return "ee.ExecMmiPand(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Por:    return "ee.ExecMmiPor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pxor:   return "ee.ExecMmiPxor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Pnor:   return "ee.ExecMmiPnor(" + std::to_string(d.rd) + ", " + std::to_string(d.rs) + ", " + std::to_string(d.rt) + ");";
        case mips::Opcode::Syscall: return "ee.HandleSyscall(" + Hex32(d.pc) + ");";
        default:
            return "ee.HandleUnsupported(" + Hex32(d.pc) + ", " + Hex32(d.raw) + ");";
    }
}

Result<RecompileOutput> StaticRecompiler::RecompileBuffer(
    std::span<const u8> elf_bytes,
    const elf::ElfAnalysisResult& analysis) {
    if (!analysis.valid_ps2_elf) {
        return Result<RecompileOutput>::Err(
            ErrorCode::ValidationFailed, "Cannot recompile invalid PS2 ELF", analysis.source_path);
    }

    RecompileOutput out;
    std::ostringstream cpp;
    cpp << "// Auto-generated by PS2 ELF Recomp SDK Static Recompiler v0.4.0\n";
    cpp << "// Source: " << analysis.source_path << "\n";
    cpp << "#include \"ps2sdk/ee/ee_runtime.hpp\"\n\n";
    cpp << "namespace ps2_game {\n\n";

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

        const auto cfg = analysis::CfgBuilder::Build(analysis.header.entry, decoded);
        cpp << "void region_" << std::hex << reg.start_vaddr << std::dec
            << "(ps2sdk::ee::EeRuntime& ee) {\n";

        for (const auto& bb : cfg.blocks) {
            cpp << "  // BasicBlock [" << Hex32(bb.start_pc) << ", " << Hex32(bb.end_pc) << ")\n";
            cpp << "L_" << std::hex << bb.start_pc << std::dec << ":\n";
            for (std::size_t i = 0; i < bb.instructions.size(); ++i) {
                const auto& d = bb.instructions[i];
                cpp << "  // " << Hex32(d.pc) << ": " << mips::R5900Decoder::Disassemble(d) << "\n";

                if (d.is_branch) {
                    const bool has_ds = d.has_delay_slot && (i + 1 < bb.instructions.size());
                    const std::string ds_stmt = has_ds ? TranslateInstruction(bb.instructions[i + 1]) : "";
                    const std::string cond = BranchCondition(d);

                    if (d.is_branch_likely && !cond.empty()) {
                        // MIPS branch-likely: delay slot executes ONLY when branch is taken
                        cpp << "  if (" << cond << ") {\n";
                        if (has_ds) cpp << "    " << ds_stmt << " // branch-likely delay slot\n";
                        cpp << "    goto L_" << std::hex << d.target << std::dec << ";\n";
                        cpp << "  }\n";
                    } else {
                        if (has_ds) {
                            cpp << "  " << ds_stmt << " // delay slot\n";
                        }
                        if (d.opcode == mips::Opcode::Jr && d.is_return) {
                            cpp << "  return;\n";
                        } else if (d.opcode == mips::Opcode::Jal) {
                            cpp << "  ee.SetGprU32(31, " << Hex32(d.pc + 8) << ");\n";
                            cpp << "  ee.DispatchCall(" << Hex32(d.target) << ");\n";
                        } else if (d.opcode == mips::Opcode::J) {
                            cpp << "  goto L_" << std::hex << d.target << std::dec << ";\n";
                        } else if (!cond.empty()) {
                            cpp << "  if (" << cond << ") goto L_" << std::hex << d.target << std::dec << ";\n";
                        } else {
                            cpp << "  ee.HandleUnsupported(" << Hex32(d.pc) << ", " << Hex32(d.raw) << ");\n";
                            out.unsupported_report.push_back({d.pc, d.raw, "Branch codegen pending"});
                            ++out.unsupported_instructions;
                        }
                    }
                    if (d.has_delay_slot) ++i;
                    ++out.translated_instructions;
                    continue;
                }

                if (!d.is_supported) {
                    ++out.unsupported_instructions;
                    out.unsupported_report.push_back({d.pc, d.raw, d.note});
                } else {
                    ++out.translated_instructions;
                }
                cpp << "  " << TranslateInstruction(d) << "\n";
            }
        }
        cpp << "}\n\n";
        ++out.function_count;
    }

    cpp << "}  // namespace ps2_game\n";
    out.cpp_source = cpp.str();
    return out;
}

}  // namespace ps2sdk::recompiler
