#include "ps2sdk/ee/ee_runtime.hpp"

#include "ps2sdk/logger.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace ps2sdk::ee {

EeRuntime::EeRuntime(std::size_t main_ram_bytes)
    : main_ram_(main_ram_bytes, 0) {
    Reset();
}

void EeRuntime::Reset() {
    gpr_.fill(Reg128{});
    cop0_.fill(0);
    cop1_ctrl_.fill(0);
    fpr_.fill(0.0f);
    interrupts_enabled_ = false;
    hi_ = 0;
    lo_ = 0;
    pc_ = 0;
    std::fill(main_ram_.begin(), main_ram_.end(), u8{0});
    scratchpad_.fill(0);
    unsupported_traps_ = 0;
    syscalls_ = 0;
}

u32 EeRuntime::GetGprU32(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) return 0;
    return static_cast<u32>(gpr_[reg].lo & 0xFFFFFFFFu);
}

i32 EeRuntime::GetGprI32(u8 reg) const noexcept {
    return static_cast<i32>(GetGprU32(reg));
}

u64 EeRuntime::GetGprU64(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) return 0;
    return gpr_[reg].lo;
}

i64 EeRuntime::GetGprI64(u8 reg) const noexcept {
    return static_cast<i64>(GetGprU64(reg));
}

Reg128 EeRuntime::GetGpr128(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) return Reg128{};
    return gpr_[reg];
}

void EeRuntime::SetGprU32(u8 reg, u32 value) noexcept {
    if (reg == 0 || reg >= 32) return;
    gpr_[reg].lo = static_cast<u64>(static_cast<i64>(static_cast<i32>(value)));
}

void EeRuntime::SetGprU64(u8 reg, u64 value) noexcept {
    if (reg == 0 || reg >= 32) return;
    gpr_[reg].lo = value;
}

void EeRuntime::SetGpr128(u8 reg, Reg128 value) noexcept {
    if (reg == 0 || reg >= 32) return;
    gpr_[reg] = value;
}

float EeRuntime::GetFpr(u8 reg) const noexcept {
    return reg < 32 ? fpr_[reg] : 0.0f;
}

void EeRuntime::SetFpr(u8 reg, float value) noexcept {
    if (reg < 32) fpr_[reg] = value;
}

u32 EeRuntime::GetCop1Ctrl(u8 reg) const noexcept {
    return reg < 32 ? cop1_ctrl_[reg] : 0u;
}

void EeRuntime::SetCop1Ctrl(u8 reg, u32 value) noexcept {
    if (reg < 32) cop1_ctrl_[reg] = value;
}

void EeRuntime::ExecMmiPaddw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) rw[i] = aw[i] + bw[i];
    Reg128 res{};
    std::memcpy(&res, rw, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPadduw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) {
        const u64 sum = static_cast<u64>(aw[i]) + static_cast<u64>(bw[i]);
        rw[i] = sum > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<u32>(sum);
    }
    Reg128 res{};
    std::memcpy(&res, rw, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPsubw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) rw[i] = aw[i] - bw[i];
    Reg128 res{};
    std::memcpy(&res, rw, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPand(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{a.lo & b.lo, a.hi & b.hi});
}

void EeRuntime::ExecMmiPor(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{a.lo | b.lo, a.hi | b.hi});
}

void EeRuntime::ExecMmiPxor(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{a.lo ^ b.lo, a.hi ^ b.hi});
}

void EeRuntime::ExecMmiPnor(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{~(a.lo | b.lo), ~(a.hi | b.hi)});
}

u8* EeRuntime::MapAddress(GuestAddress addr, std::size_t access_size) {
    if (addr >= kScratchpadBase && addr < kScratchpadBase + kScratchpadSize) {
        const std::size_t off = addr - kScratchpadBase;
        return (off + access_size <= kScratchpadSize) ? scratchpad_.data() + off : nullptr;
    }
    const std::size_t phys = addr & 0x1FFFFFFFu;
    return (phys + access_size <= main_ram_.size()) ? main_ram_.data() + phys : nullptr;
}

const u8* EeRuntime::MapAddress(GuestAddress addr, std::size_t access_size) const {
    if (addr >= kScratchpadBase && addr < kScratchpadBase + kScratchpadSize) {
        const std::size_t off = addr - kScratchpadBase;
        return (off + access_size <= kScratchpadSize) ? scratchpad_.data() + off : nullptr;
    }
    const std::size_t phys = addr & 0x1FFFFFFFu;
    return (phys + access_size <= main_ram_.size()) ? main_ram_.data() + phys : nullptr;
}

u8 EeRuntime::Read8(GuestAddress addr) const {
    const u8* p = MapAddress(addr, 1);
    return p ? *p : 0;
}

u16 EeRuntime::Read16(GuestAddress addr) const {
    const u8* p = MapAddress(addr, 2);
    if (!p) return 0;
    u16 v = 0;
    std::memcpy(&v, p, 2);
    return v;
}

u32 EeRuntime::Read32(GuestAddress addr) const {
    const u8* p = MapAddress(addr, 4);
    if (!p) return 0;
    u32 v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

u64 EeRuntime::Read64(GuestAddress addr) const {
    const u8* p = MapAddress(addr, 8);
    if (!p) return 0;
    u64 v = 0;
    std::memcpy(&v, p, 8);
    return v;
}

Reg128 EeRuntime::Read128(GuestAddress addr) const {
    const GuestAddress aligned = addr & ~0xFu;  // LQ masks low 4 bits
    const u8* p = MapAddress(aligned, 16);
    Reg128 v{};
    if (p) std::memcpy(&v, p, 16);
    return v;
}

void EeRuntime::Write8(GuestAddress addr, u8 value) {
    u8* p = MapAddress(addr, 1);
    if (p) *p = value;
}

void EeRuntime::Write16(GuestAddress addr, u16 value) {
    u8* p = MapAddress(addr, 2);
    if (p) std::memcpy(p, &value, 2);
}

void EeRuntime::Write32(GuestAddress addr, u32 value) {
    u8* p = MapAddress(addr, 4);
    if (p) std::memcpy(p, &value, 4);
}

void EeRuntime::Write64(GuestAddress addr, u64 value) {
    u8* p = MapAddress(addr, 8);
    if (p) std::memcpy(p, &value, 8);
}

void EeRuntime::Write128(GuestAddress addr, Reg128 value) {
    const GuestAddress aligned = addr & ~0xFu;  // SQ masks low 4 bits
    u8* p = MapAddress(aligned, 16);
    if (p) std::memcpy(p, &value, 16);
}

void EeRuntime::RegisterFunction(GuestAddress vaddr, FunctionHandler fn) {
    dispatch_table_[vaddr] = std::move(fn);
}

void EeRuntime::DispatchCall(GuestAddress vaddr) {
    const auto it = dispatch_table_.find(vaddr);
    if (it != dispatch_table_.end() && it->second) {
        it->second(*this);
        return;
    }
    Logger::Instance().Warn("ee-runtime", "Unregistered call target");
}

void EeRuntime::SetSyscallHandler(SyscallHandler handler) {
    syscall_handler_ = std::move(handler);
}

void EeRuntime::SetUnsupportedHandler(UnsupportedHandler handler) {
    unsupported_handler_ = std::move(handler);
}

void EeRuntime::HandleSyscall(GuestAddress pc) {
    ++syscalls_;
    const u32 syscall_id = GetGprU32(3);  // $v1 holds PS2 EE syscall number
    if (syscall_handler_) {
        syscall_handler_(*this, pc, syscall_id);
    }
}

void EeRuntime::HandleUnsupported(GuestAddress pc, u32 raw) {
    ++unsupported_traps_;
    if (unsupported_handler_) {
        unsupported_handler_(*this, pc, raw);
    } else {
        Logger::Instance().Error("ee-runtime", "Unsupported R5900 instruction trap");
    }
}

bool EeRuntime::StepInterpreter(GuestAddress pc, u32 raw) {
    pc_ = pc;
    const auto d = mips::R5900Decoder::Decode(pc, raw);
    switch (d.opcode) {
        case mips::Opcode::Nop:    return true;
        case mips::Opcode::Sync:   return true;
        case mips::Opcode::Ei:     SetInterruptsEnabled(true); return true;
        case mips::Opcode::Di:     SetInterruptsEnabled(false); return true;
        case mips::Opcode::Add:
        case mips::Opcode::Addu:   SetGprU32(d.rd, GetGprU32(d.rs) + GetGprU32(d.rt)); return true;
        case mips::Opcode::Sub:
        case mips::Opcode::Subu:   SetGprU32(d.rd, GetGprU32(d.rs) - GetGprU32(d.rt)); return true;
        case mips::Opcode::Dadd:
        case mips::Opcode::Daddu:  SetGprU64(d.rd, GetGprU64(d.rs) + GetGprU64(d.rt)); return true;
        case mips::Opcode::Dsub:
        case mips::Opcode::Dsubu:  SetGprU64(d.rd, GetGprU64(d.rs) - GetGprU64(d.rt)); return true;
        case mips::Opcode::And:    SetGprU64(d.rd, GetGprU64(d.rs) & GetGprU64(d.rt)); return true;
        case mips::Opcode::Or:     SetGprU64(d.rd, GetGprU64(d.rs) | GetGprU64(d.rt)); return true;
        case mips::Opcode::Xor:    SetGprU64(d.rd, GetGprU64(d.rs) ^ GetGprU64(d.rt)); return true;
        case mips::Opcode::Nor:    SetGprU64(d.rd, ~(GetGprU64(d.rs) | GetGprU64(d.rt))); return true;
        case mips::Opcode::Slt:    SetGprU32(d.rd, GetGprI64(d.rs) < GetGprI64(d.rt) ? 1u : 0u); return true;
        case mips::Opcode::Sltu:   SetGprU32(d.rd, GetGprU64(d.rs) < GetGprU64(d.rt) ? 1u : 0u); return true;
        case mips::Opcode::Sll:    SetGprU32(d.rd, GetGprU32(d.rt) << d.sa); return true;
        case mips::Opcode::Srl:    SetGprU32(d.rd, GetGprU32(d.rt) >> d.sa); return true;
        case mips::Opcode::Sra:    SetGprU32(d.rd, static_cast<u32>(GetGprI32(d.rt) >> d.sa)); return true;
        case mips::Opcode::Dsll:   SetGprU64(d.rd, GetGprU64(d.rt) << d.sa); return true;
        case mips::Opcode::Dsrl:   SetGprU64(d.rd, GetGprU64(d.rt) >> d.sa); return true;
        case mips::Opcode::Dsra:   SetGprU64(d.rd, static_cast<u64>(GetGprI64(d.rt) >> d.sa)); return true;
        case mips::Opcode::Dsll32: SetGprU64(d.rd, GetGprU64(d.rt) << (d.sa + 32)); return true;
        case mips::Opcode::Dsrl32: SetGprU64(d.rd, GetGprU64(d.rt) >> (d.sa + 32)); return true;
        case mips::Opcode::Dsra32: SetGprU64(d.rd, static_cast<u64>(GetGprI64(d.rt) >> (d.sa + 32))); return true;
        case mips::Opcode::Mult: {
            const i64 prod = static_cast<i64>(GetGprI32(d.rs)) * static_cast<i64>(GetGprI32(d.rt));
            lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(prod & 0xFFFFFFFFLL)));
            hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>((prod >> 32) & 0xFFFFFFFFLL)));
            return true;
        }
        case mips::Opcode::Multu: {
            const u64 prod = static_cast<u64>(GetGprU32(d.rs)) * static_cast<u64>(GetGprU32(d.rt));
            lo_ = static_cast<u32>(prod & 0xFFFFFFFFull);
            hi_ = static_cast<u32>((prod >> 32) & 0xFFFFFFFFull);
            return true;
        }
        case mips::Opcode::Div: {
            const i32 denom = GetGprI32(d.rt);
            if (denom != 0) {
                lo_ = static_cast<u64>(static_cast<i64>(GetGprI32(d.rs) / denom));
                hi_ = static_cast<u64>(static_cast<i64>(GetGprI32(d.rs) % denom));
            }
            return true;
        }
        case mips::Opcode::Divu: {
            const u32 denom = GetGprU32(d.rt);
            if (denom != 0) {
                lo_ = GetGprU32(d.rs) / denom;
                hi_ = GetGprU32(d.rs) % denom;
            }
            return true;
        }
        case mips::Opcode::Mfhi:  SetGprU32(d.rd, static_cast<u32>(hi_)); return true;
        case mips::Opcode::Mflo:  SetGprU32(d.rd, static_cast<u32>(lo_)); return true;
        case mips::Opcode::Mthi:  hi_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mtlo:  lo_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Addi:
        case mips::Opcode::Addiu: SetGprU32(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Slti:  SetGprU32(d.rt, GetGprI64(d.rs) < static_cast<i64>(d.imm) ? 1u : 0u); return true;
        case mips::Opcode::Sltiu: SetGprU32(d.rt, GetGprU64(d.rs) < static_cast<u64>(static_cast<i64>(d.imm)) ? 1u : 0u); return true;
        case mips::Opcode::Andi:  SetGprU64(d.rt, GetGprU64(d.rs) & d.uimm); return true;
        case mips::Opcode::Ori:   SetGprU64(d.rt, GetGprU64(d.rs) | d.uimm); return true;
        case mips::Opcode::Xori:  SetGprU64(d.rt, GetGprU64(d.rs) ^ d.uimm); return true;
        case mips::Opcode::Lui:   SetGprU32(d.rt, static_cast<u32>(d.uimm) << 16); return true;
        case mips::Opcode::Lb:    SetGprU32(d.rt, static_cast<u32>(static_cast<i32>(static_cast<i8>(Read8(GetGprU32(d.rs) + static_cast<u32>(d.imm)))))); return true;
        case mips::Opcode::Lbu:   SetGprU32(d.rt, Read8(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lh:    SetGprU32(d.rt, static_cast<u32>(static_cast<i32>(static_cast<i16>(Read16(GetGprU32(d.rs) + static_cast<u32>(d.imm)))))); return true;
        case mips::Opcode::Lhu:   SetGprU32(d.rt, Read16(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lw:    SetGprU32(d.rt, Read32(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Ld:    SetGprU64(d.rt, Read64(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lq:    SetGpr128(d.rt, Read128(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Sb:    Write8(GetGprU32(d.rs) + static_cast<u32>(d.imm), static_cast<u8>(GetGprU32(d.rt))); return true;
        case mips::Opcode::Sh:    Write16(GetGprU32(d.rs) + static_cast<u32>(d.imm), static_cast<u16>(GetGprU32(d.rt))); return true;
        case mips::Opcode::Sw:    Write32(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGprU32(d.rt)); return true;
        case mips::Opcode::Sd:    Write64(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGprU64(d.rt)); return true;
        case mips::Opcode::Sq:    Write128(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGpr128(d.rt)); return true;
        case mips::Opcode::Mtc1: {
            u32 bits = GetGprU32(d.rt);
            float f = 0.0f;
            std::memcpy(&f, &bits, 4);
            SetFpr(d.fs, f);
            return true;
        }
        case mips::Opcode::Mfc1: {
            float f = GetFpr(d.fs);
            u32 bits = 0;
            std::memcpy(&bits, &f, 4);
            SetGprU32(d.rt, bits);
            return true;
        }
        case mips::Opcode::Ctc1:  SetCop1Ctrl(d.fs, GetGprU32(d.rt)); return true;
        case mips::Opcode::Cfc1:  SetGprU32(d.rt, GetCop1Ctrl(d.fs)); return true;
        case mips::Opcode::AddS:  SetFpr(d.fd, GetFpr(d.fs) + GetFpr(d.ft)); return true;
        case mips::Opcode::SubS:  SetFpr(d.fd, GetFpr(d.fs) - GetFpr(d.ft)); return true;
        case mips::Opcode::MulS:  SetFpr(d.fd, GetFpr(d.fs) * GetFpr(d.ft)); return true;
        case mips::Opcode::DivS:  if (GetFpr(d.ft) != 0.0f) SetFpr(d.fd, GetFpr(d.fs) / GetFpr(d.ft)); return true;
        case mips::Opcode::MovS:  SetFpr(d.fd, GetFpr(d.fs)); return true;
        case mips::Opcode::Paddw: ExecMmiPaddw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Padduw: ExecMmiPadduw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psubw: ExecMmiPsubw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pand:  ExecMmiPand(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Por:   ExecMmiPor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pxor:  ExecMmiPxor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pnor:  ExecMmiPnor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Syscall: HandleSyscall(pc); return true;
        default:
            HandleUnsupported(pc, raw);
            return false;
    }
}

}  // namespace ps2sdk::ee
