#include "ps2sdk/ee/ee_runtime.hpp"

#include "ps2sdk/logger.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <algorithm>
#include <cmath>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace ps2sdk::ee {

namespace {

std::string Hex32(u32 v) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return oss.str();
}

}  // namespace

EeRuntime::EeRuntime(std::size_t main_ram_bytes)
    : main_ram_(main_ram_bytes, 0) {
    Reset();
}

void EeRuntime::Reset() {
    gpr_.fill(Reg128{});
    cop0_.fill(0);
    cop1_ctrl_.fill(0);
    cop2_vf_.fill(Reg128{});
    cop2_vf_[0].hi = 0x3F80000000000000ull;  // w = 1.0f
    cop2_ctrl_.fill(0);
    fpr_.fill(0.0f);
    fpu_acc_ = 0.0f;
    fpu_cond_ = false;
    interrupts_enabled_ = false;
    hi_ = 0;
    lo_ = 0;
    hi1_ = 0;
    lo1_ = 0;
    sa_ = 0;
    pc_ = 0;
    ClearBranchState();
    std::fill(main_ram_.begin(), main_ram_.end(), u8{0});
    scratchpad_.fill(0);
    stats_ = EeStats{};
    trace_.clear();
    last_unsupported_diag_.clear();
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

void EeRuntime::ExecMult(u8 rs, u8 rt) noexcept {
    const i64 prod = static_cast<i64>(GetGprI32(rs)) * static_cast<i64>(GetGprI32(rt));
    lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(prod & 0xFFFFFFFFLL)));
    hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>((prod >> 32) & 0xFFFFFFFFLL)));
}

void EeRuntime::ExecMultu(u8 rs, u8 rt) noexcept {
    const u64 prod = static_cast<u64>(GetGprU32(rs)) * static_cast<u64>(GetGprU32(rt));
    lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(prod & 0xFFFFFFFFull)));
    hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>((prod >> 32) & 0xFFFFFFFFull)));
}

void EeRuntime::ExecDiv(u8 rs, u8 rt) noexcept {
    const i32 num = GetGprI32(rs);
    const i32 denom = GetGprI32(rt);
    if (denom == 0) {
        lo_ = num < 0 ? 1ull : 0xFFFFFFFFFFFFFFFFull;
        hi_ = static_cast<u64>(static_cast<i64>(num));
        return;
    }
    if (num == static_cast<i32>(0x80000000u) && denom == -1) {
        lo_ = static_cast<u64>(static_cast<i64>(num));
        hi_ = 0;
        return;
    }
    lo_ = static_cast<u64>(static_cast<i64>(num / denom));
    hi_ = static_cast<u64>(static_cast<i64>(num % denom));
}

void EeRuntime::ExecDivu(u8 rs, u8 rt) noexcept {
    const u32 num = GetGprU32(rs);
    const u32 denom = GetGprU32(rt);
    if (denom == 0) {
        lo_ = 0xFFFFFFFFFFFFFFFFull;
        hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num)));
        return;
    }
    lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num / denom)));
    hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num % denom)));
}

void EeRuntime::ExecMult1(u8 rs, u8 rt) noexcept {
    const i64 prod = static_cast<i64>(GetGprI32(rs)) * static_cast<i64>(GetGprI32(rt));
    lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(prod & 0xFFFFFFFFLL)));
    hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>((prod >> 32) & 0xFFFFFFFFLL)));
}

void EeRuntime::ExecMultu1(u8 rs, u8 rt) noexcept {
    const u64 prod = static_cast<u64>(GetGprU32(rs)) * static_cast<u64>(GetGprU32(rt));
    lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(prod & 0xFFFFFFFFull)));
    hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>((prod >> 32) & 0xFFFFFFFFull)));
}

void EeRuntime::ExecDiv1(u8 rs, u8 rt) noexcept {
    const i32 num = GetGprI32(rs);
    const i32 denom = GetGprI32(rt);
    if (denom == 0) {
        lo1_ = num < 0 ? 1ull : 0xFFFFFFFFFFFFFFFFull;
        hi1_ = static_cast<u64>(static_cast<i64>(num));
        return;
    }
    if (num == static_cast<i32>(0x80000000u) && denom == -1) {
        lo1_ = static_cast<u64>(static_cast<i64>(num));
        hi1_ = 0;
        return;
    }
    lo1_ = static_cast<u64>(static_cast<i64>(num / denom));
    hi1_ = static_cast<u64>(static_cast<i64>(num % denom));
}

void EeRuntime::ExecDivu1(u8 rs, u8 rt) noexcept {
    const u32 num = GetGprU32(rs);
    const u32 denom = GetGprU32(rt);
    if (denom == 0) {
        lo1_ = 0xFFFFFFFFFFFFFFFFull;
        hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num)));
        return;
    }
    lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num / denom)));
    hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(num % denom)));
}

u32 EeRuntime::GetCop0(u8 reg) const noexcept {
    return reg < 32 ? cop0_[reg] : 0u;
}

void EeRuntime::SetCop0(u8 reg, u32 value) noexcept {
    if (reg >= 32) return;
    cop0_[reg] = value;
    if (reg == kCop0Status) {
        interrupts_enabled_ = (value & (1u << 16)) != 0 || (value & 1u) != 0;
    }
}

void EeRuntime::SetInterruptsEnabled(bool enabled) noexcept {
    interrupts_enabled_ = enabled;
    if (enabled) {
        cop0_[kCop0Status] |= (1u << 16);
    } else {
        cop0_[kCop0Status] &= ~(1u << 16);
    }
}

float EeRuntime::GetFpr(u8 reg) const noexcept {
    return reg < 32 ? fpr_[reg] : 0.0f;
}

void EeRuntime::SetFpr(u8 reg, float value) noexcept {
    if (reg < 32) fpr_[reg] = value;
}

void EeRuntime::SetFpuCond(bool cond) noexcept {
    fpu_cond_ = cond;
    if (cond) {
        cop1_ctrl_[31] |= (1u << 23);
    } else {
        cop1_ctrl_[31] &= ~(1u << 23);
    }
}

u32 EeRuntime::GetCop1Ctrl(u8 reg) const noexcept {
    return reg < 32 ? cop1_ctrl_[reg] : 0u;
}

void EeRuntime::SetCop1Ctrl(u8 reg, u32 value) noexcept {
    if (reg < 32) {
        cop1_ctrl_[reg] = value;
        if (reg == 31) {
            fpu_cond_ = (value & (1u << 23)) != 0;
        }
    }
}

void EeRuntime::ExecMtc1(u8 rt, u8 fs) noexcept {
    const u32 bits = GetGprU32(rt);
    float f = 0.0f;
    std::memcpy(&f, &bits, 4);
    SetFpr(fs, f);
}

void EeRuntime::ExecMfc1(u8 rt, u8 fs) noexcept {
    const float f = GetFpr(fs);
    u32 bits = 0;
    std::memcpy(&bits, &f, 4);
    SetGprU32(rt, bits);
}

void EeRuntime::ExecMmiPaddb(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u8 ab[16], bb[16], rb[16];
    std::memcpy(ab, &a, 16);
    std::memcpy(bb, &b, 16);
    for (int i = 0; i < 16; ++i) rb[i] = static_cast<u8>(ab[i] + bb[i]);
    Reg128 res{};
    std::memcpy(&res, rb, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPaddh(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u16 ah[8], bh[8], rh[8];
    std::memcpy(ah, &a, 16);
    std::memcpy(bh, &b, 16);
    for (int i = 0; i < 8; ++i) rh[i] = static_cast<u16>(ah[i] + bh[i]);
    Reg128 res{};
    std::memcpy(&res, rh, 16);
    SetGpr128(rd, res);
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

void EeRuntime::ExecMmiPsubb(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u8 ab[16], bb[16], rb[16];
    std::memcpy(ab, &a, 16);
    std::memcpy(bb, &b, 16);
    for (int i = 0; i < 16; ++i) rb[i] = static_cast<u8>(ab[i] - bb[i]);
    Reg128 res{};
    std::memcpy(&res, rb, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPsubh(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u16 ah[8], bh[8], rh[8];
    std::memcpy(ah, &a, 16);
    std::memcpy(bh, &b, 16);
    for (int i = 0; i < 8; ++i) rh[i] = static_cast<u16>(ah[i] - bh[i]);
    Reg128 res{};
    std::memcpy(&res, rh, 16);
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

void EeRuntime::ExecMmiPsubuw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) rw[i] = (aw[i] > bw[i]) ? (aw[i] - bw[i]) : 0u;
    Reg128 res{};
    std::memcpy(&res, rw, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPmaxw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    i32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) rw[i] = std::max(aw[i], bw[i]);
    Reg128 res{};
    std::memcpy(&res, rw, 16);
    SetGpr128(rd, res);
}

void EeRuntime::ExecMmiPminw(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    i32 aw[4], bw[4], rw[4];
    std::memcpy(aw, &a, 16);
    std::memcpy(bw, &b, 16);
    for (int i = 0; i < 4; ++i) rw[i] = std::min(aw[i], bw[i]);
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

void EeRuntime::ExecMmiPcpyld(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{b.lo, a.lo});
}

void EeRuntime::ExecMmiPcpyud(u8 rd, u8 rs, u8 rt) noexcept {
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    SetGpr128(rd, Reg128{a.hi, b.hi});
}

void EeRuntime::ExecMmiPcpyh(u8 rd, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 b = GetGpr128(rt);
    const u16 h_lo = static_cast<u16>(b.lo & 0xFFFFu);
    const u16 h_hi = static_cast<u16>(b.hi & 0xFFFFu);
    u16 out[8]{h_lo, h_lo, h_lo, h_lo, h_hi, h_hi, h_hi, h_hi};
    Reg128 res{};
    std::memcpy(&res, out, sizeof(res));
    SetGpr128(rd, res);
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
    if (mmio_write_cb_ && mmio_write_cb_(addr, static_cast<u64>(value), 4u)) return;
    u8* p = MapAddress(addr, 4);
    if (p) std::memcpy(p, &value, 4);
}

void EeRuntime::Write64(GuestAddress addr, u64 value) {
    if (mmio_write_cb_ && mmio_write_cb_(addr, value, 8u)) return;
    u8* p = MapAddress(addr, 8);
    if (p) std::memcpy(p, &value, 8);
}

void EeRuntime::Write128(GuestAddress addr, Reg128 value) {
    const GuestAddress aligned = addr & ~0xFu;  // SQ masks low 4 bits
    u8* p = MapAddress(aligned, 16);
    if (p) std::memcpy(p, &value, 16);
}

bool EeRuntime::LoadBuffer(GuestAddress vaddr, const u8* src, std::size_t size) {
    if (!src || size == 0) return true;
    u8* dst = MapAddress(vaddr, size);
    if (!dst) return false;
    std::memcpy(dst, src, size);
    return true;
}

void EeRuntime::RegisterFunction(GuestAddress vaddr, FunctionHandler fn) {
    dispatch_table_[vaddr] = std::move(fn);
}

bool EeRuntime::HasFunction(GuestAddress vaddr) const {
    return dispatch_table_.find(vaddr) != dispatch_table_.end();
}

void EeRuntime::DispatchCall(GuestAddress vaddr) {
    if (mode_ == ExecutionMode::InterpreterFallback) {
        ++stats_.fallback_transitions;
        RunInterpreter(vaddr, 100000, GetGprU32(31));
        return;
    }
    const auto it = dispatch_table_.find(vaddr);
    if (it != dispatch_table_.end() && it->second) {
        it->second(*this);
        return;
    }
    if (mode_ == ExecutionMode::Mixed) {
        const u32 word = Read32(vaddr);
        if (word != 0) {
            ++stats_.fallback_transitions;
            RunInterpreter(vaddr, 100000, GetGprU32(31));
            return;
        }
    }
    Logger::Instance().Warn("ee-runtime", "Unregistered call target " + Hex32(vaddr));
}

void EeRuntime::SetSyscallHandler(SyscallHandler handler) {
    syscall_handler_ = std::move(handler);
}

void EeRuntime::SetUnsupportedHandler(UnsupportedHandler handler) {
    unsupported_handler_ = std::move(handler);
}

void EeRuntime::SetExceptionHandler(ExceptionHandler handler) {
    exception_handler_ = std::move(handler);
}

void EeRuntime::HandleSyscall(GuestAddress pc) {
    ++stats_.syscall_count;
    cop0_[kCop0Epc] = pc;
    cop0_[kCop0Cause] = static_cast<u32>(ExceptionCode::Syscall) << 2;
    const u32 syscall_id = GetGprU32(3);  // $v1 holds PS2 EE syscall number
    if (syscall_handler_) {
        syscall_handler_(*this, pc, syscall_id);
    }
}

void EeRuntime::HandleBreak(GuestAddress pc) {
    RaiseException(ExceptionCode::Breakpoint, pc);
}

void EeRuntime::RaiseException(ExceptionCode code, GuestAddress pc) {
    ++stats_.exception_count;
    cop0_[kCop0Epc] = pc;
    cop0_[kCop0Cause] = static_cast<u32>(code) << 2;
    if (exception_handler_) {
        exception_handler_(*this, code, pc);
    }
}

void EeRuntime::HandleUnsupported(GuestAddress pc, u32 raw) {
    ++stats_.unsupported_instructions;
    const auto d = mips::R5900Decoder::Decode(pc, raw);
    std::ostringstream oss;
    oss << "Unsupported R5900 instruction at " << Hex32(pc)
        << " raw=" << Hex32(raw)
        << " op=0x" << std::hex << static_cast<int>(d.primary_opcode) << std::dec
        << " category=" << mips::CategoryToString(d.category)
        << " reason=" << (d.note.empty() ? "unimplemented opcode" : d.note);
    last_unsupported_diag_ = oss.str();
    if (unsupported_handler_) {
        unsupported_handler_(*this, pc, raw);
    } else {
        Logger::Instance().Error("ee-runtime", last_unsupported_diag_);
    }
}

void EeRuntime::SetTraceEnabled(bool enabled, std::size_t max_entries) {
    trace_enabled_ = enabled;
    trace_limit_ = max_entries;
    if (!enabled) trace_.clear();
}

void EeRuntime::RecordTrace(GuestAddress pc, u32 raw, bool interpreted) {
    if (!trace_enabled_ || trace_limit_ == 0) return;
    if (trace_.size() >= trace_limit_) {
        trace_.pop_front();
    }
    trace_.push_back(TraceEntry{pc, raw, interpreted});
}

bool EeRuntime::StepInterpreter(GuestAddress pc, u32 raw) {
    pc_ = pc;
    ++stats_.interpreter_instructions;
    ++stats_.total_instructions;
    RecordTrace(pc, raw, true);

    const auto d = mips::R5900Decoder::Decode(pc, raw);
    auto schedule_branch = [&](bool cond, GuestAddress target, bool likely) {
        ++stats_.branch_count;
        if (cond) {
            branch_pending_ = true;
            branch_target_ = target;
            in_delay_slot_ = true;
            nullify_delay_slot_ = false;
        } else if (likely) {
            branch_pending_ = false;
            in_delay_slot_ = false;
            nullify_delay_slot_ = true;
        }
    };

    switch (d.opcode) {
        case mips::Opcode::Nop:    return true;
        case mips::Opcode::Sync:   return true;
        case mips::Opcode::Cache:  return true;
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
        case mips::Opcode::Movz:   if (GetGprU64(d.rt) == 0) SetGprU64(d.rd, GetGprU64(d.rs)); return true;
        case mips::Opcode::Movn:   if (GetGprU64(d.rt) != 0) SetGprU64(d.rd, GetGprU64(d.rs)); return true;
        case mips::Opcode::Slt:    SetGprU32(d.rd, GetGprI64(d.rs) < GetGprI64(d.rt) ? 1u : 0u); return true;
        case mips::Opcode::Sltu:   SetGprU32(d.rd, GetGprU64(d.rs) < GetGprU64(d.rt) ? 1u : 0u); return true;
        case mips::Opcode::Sll:    SetGprU32(d.rd, GetGprU32(d.rt) << d.sa); return true;
        case mips::Opcode::Srl:    SetGprU32(d.rd, GetGprU32(d.rt) >> d.sa); return true;
        case mips::Opcode::Sra:    SetGprU32(d.rd, static_cast<u32>(GetGprI32(d.rt) >> d.sa)); return true;
        case mips::Opcode::Sllv:   SetGprU32(d.rd, GetGprU32(d.rt) << (GetGprU32(d.rs) & 0x1Fu)); return true;
        case mips::Opcode::Srlv:   SetGprU32(d.rd, GetGprU32(d.rt) >> (GetGprU32(d.rs) & 0x1Fu)); return true;
        case mips::Opcode::Srav:   SetGprU32(d.rd, static_cast<u32>(GetGprI32(d.rt) >> (GetGprU32(d.rs) & 0x1Fu))); return true;
        case mips::Opcode::Dsllv:  SetGprU64(d.rd, GetGprU64(d.rt) << (GetGprU32(d.rs) & 0x3Fu)); return true;
        case mips::Opcode::Dsrlv:  SetGprU64(d.rd, GetGprU64(d.rt) >> (GetGprU32(d.rs) & 0x3Fu)); return true;
        case mips::Opcode::Dsrav:  SetGprU64(d.rd, static_cast<u64>(GetGprI64(d.rt) >> (GetGprU32(d.rs) & 0x3Fu))); return true;
        case mips::Opcode::Dsll:   SetGprU64(d.rd, GetGprU64(d.rt) << d.sa); return true;
        case mips::Opcode::Dsrl:   SetGprU64(d.rd, GetGprU64(d.rt) >> d.sa); return true;
        case mips::Opcode::Dsra:   SetGprU64(d.rd, static_cast<u64>(GetGprI64(d.rt) >> d.sa)); return true;
        case mips::Opcode::Dsll32: SetGprU64(d.rd, GetGprU64(d.rt) << (d.sa + 32)); return true;
        case mips::Opcode::Dsrl32: SetGprU64(d.rd, GetGprU64(d.rt) >> (d.sa + 32)); return true;
        case mips::Opcode::Dsra32: SetGprU64(d.rd, static_cast<u64>(GetGprI64(d.rt) >> (d.sa + 32))); return true;
        case mips::Opcode::Mult:   ExecMult(d.rs, d.rt); return true;
        case mips::Opcode::Multu:  ExecMultu(d.rs, d.rt); return true;
        case mips::Opcode::Div:    ExecDiv(d.rs, d.rt); return true;
        case mips::Opcode::Divu:   ExecDivu(d.rs, d.rt); return true;
        case mips::Opcode::Mult1:  ExecMult1(d.rs, d.rt); return true;
        case mips::Opcode::Multu1: ExecMultu1(d.rs, d.rt); return true;
        case mips::Opcode::Div1:   ExecDiv1(d.rs, d.rt); return true;
        case mips::Opcode::Divu1:  ExecDivu1(d.rs, d.rt); return true;
        case mips::Opcode::Mfhi:   SetGprU64(d.rd, hi_); return true;
        case mips::Opcode::Mflo:   SetGprU64(d.rd, lo_); return true;
        case mips::Opcode::Mthi:   hi_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mtlo:   lo_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mfhi1:  SetGprU64(d.rd, hi1_); return true;
        case mips::Opcode::Mflo1:  SetGprU64(d.rd, lo1_); return true;
        case mips::Opcode::Mthi1:  hi1_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mtlo1:  lo1_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Addi:
        case mips::Opcode::Addiu:  SetGprU32(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Daddiu: SetGprU64(d.rt, GetGprU64(d.rs) + static_cast<u64>(static_cast<i64>(d.imm))); return true;
        case mips::Opcode::Ldl:    ExecLdl(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Ldr:    ExecLdr(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Sdl:    ExecSdl(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Sdr:    ExecSdr(d.rt, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Mtsab:  ExecMtsab(d.rs, d.imm); return true;
        case mips::Opcode::Mtsah:  ExecMtsah(d.rs, d.imm); return true;
        case mips::Opcode::Qmfc2:  ExecQmfc2(d.rt, d.fs); return true;
        case mips::Opcode::Qmtc2:  ExecQmtc2(d.rt, d.fs); return true;
        case mips::Opcode::Cfc2:   ExecCfc2(d.rt, d.fs); return true;
        case mips::Opcode::Ctc2:   ExecCtc2(d.rt, d.fs); return true;
        case mips::Opcode::Lqc2:   ExecLqc2(d.ft, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Sqc2:   ExecSqc2(d.ft, GetGprU32(d.rs) + static_cast<u32>(d.imm)); return true;
        case mips::Opcode::Vnop:
        case mips::Opcode::Vwaitq: return true;
        case mips::Opcode::Vadd:   ExecVu0MacroVec(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 0); return true;
        case mips::Opcode::Vsub:   ExecVu0MacroVec(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 1); return true;
        case mips::Opcode::Vmul:   ExecVu0MacroVec(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 2); return true;
        case mips::Opcode::Vmax:   ExecVu0MacroVec(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 3); return true;
        case mips::Opcode::Vmin:   ExecVu0MacroVec(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 4); return true;
        case mips::Opcode::VaddBc: ExecVu0MacroBc(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 0, static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::VsubBc: ExecVu0MacroBc(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 1, static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::VmulBc:   ExecVu0MacroBc(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 2, static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::VmulaBc:  ExecVu0MacroAccBc(d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 0, static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::VmaddBc:  ExecVu0MacroMaddBc(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::VmaddaBc: ExecVu0MacroAccBc(d.fs, d.ft, static_cast<u8>(d.rs & 0xFu), 1, static_cast<u8>(d.raw & 0x3u)); return true;
        case mips::Opcode::Vmulq:    ExecVu0MacroQOp(d.fd, d.fs, static_cast<u8>(d.rs & 0xFu), 1); return true;
        case mips::Opcode::Vaddq:    ExecVu0MacroQOp(d.fd, d.fs, static_cast<u8>(d.rs & 0xFu), 0); return true;
        case mips::Opcode::Vopmula:  ExecVu0MacroOpMula(d.fs, d.ft, static_cast<u8>(d.rs & 0xFu)); return true;
        case mips::Opcode::Vopmum:   ExecVu0MacroOpMum(d.fd, d.fs, d.ft, static_cast<u8>(d.rs & 0xFu)); return true;
        case mips::Opcode::Vabs:     ExecVu0MacroUnary(d.ft, d.fs, static_cast<u8>(d.rs & 0xFu), 0); return true;
        case mips::Opcode::Vftoi0:   ExecVu0MacroUnary(d.ft, d.fs, static_cast<u8>(d.rs & 0xFu), 1); return true;
        case mips::Opcode::Vdiv:     ExecVu0MacroQ(d.fs, d.ft, static_cast<u8>((d.raw >> 21) & 3u), static_cast<u8>((d.raw >> 23) & 3u), 0); return true;
        case mips::Opcode::Vsqrt:    ExecVu0MacroQ(d.fs, d.ft, static_cast<u8>((d.raw >> 21) & 3u), static_cast<u8>((d.raw >> 23) & 3u), 1); return true;
        case mips::Opcode::Vrsqrt:   ExecVu0MacroQ(d.fs, d.ft, static_cast<u8>((d.raw >> 21) & 3u), static_cast<u8>((d.raw >> 23) & 3u), 2); return true;
        case mips::Opcode::Slti:   SetGprU32(d.rt, GetGprI64(d.rs) < static_cast<i64>(d.imm) ? 1u : 0u); return true;
        case mips::Opcode::Sltiu:  SetGprU32(d.rt, GetGprU64(d.rs) < static_cast<u64>(static_cast<i64>(d.imm)) ? 1u : 0u); return true;
        case mips::Opcode::Andi:   SetGprU64(d.rt, GetGprU64(d.rs) & d.uimm); return true;
        case mips::Opcode::Ori:    SetGprU64(d.rt, GetGprU64(d.rs) | d.uimm); return true;
        case mips::Opcode::Xori:   SetGprU64(d.rt, GetGprU64(d.rs) ^ d.uimm); return true;
        case mips::Opcode::Lui:    SetGprU32(d.rt, static_cast<u32>(d.uimm) << 16); return true;
        case mips::Opcode::Lb:     SetGprU32(d.rt, static_cast<u32>(static_cast<i32>(static_cast<i8>(Read8(GetGprU32(d.rs) + static_cast<u32>(d.imm)))))); return true;
        case mips::Opcode::Lbu:    SetGprU32(d.rt, Read8(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lh:     SetGprU32(d.rt, static_cast<u32>(static_cast<i32>(static_cast<i16>(Read16(GetGprU32(d.rs) + static_cast<u32>(d.imm)))))); return true;
        case mips::Opcode::Lhu:    SetGprU32(d.rt, Read16(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lw:     SetGprU32(d.rt, Read32(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lwu:    SetGprU64(d.rt, static_cast<u64>(Read32(GetGprU32(d.rs) + static_cast<u32>(d.imm)))); return true;
        case mips::Opcode::Ld:     SetGprU64(d.rt, Read64(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Lq:     SetGpr128(d.rt, Read128(GetGprU32(d.rs) + static_cast<u32>(d.imm))); return true;
        case mips::Opcode::Sb:     Write8(GetGprU32(d.rs) + static_cast<u32>(d.imm), static_cast<u8>(GetGprU32(d.rt))); return true;
        case mips::Opcode::Sh:     Write16(GetGprU32(d.rs) + static_cast<u32>(d.imm), static_cast<u16>(GetGprU32(d.rt))); return true;
        case mips::Opcode::Sw:     Write32(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGprU32(d.rt)); return true;
        case mips::Opcode::Sd:     Write64(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGprU64(d.rt)); return true;
        case mips::Opcode::Sq:     Write128(GetGprU32(d.rs) + static_cast<u32>(d.imm), GetGpr128(d.rt)); return true;
        case mips::Opcode::Lwl: {
            const GuestAddress addr = GetGprU32(d.rs) + static_cast<u32>(d.imm);
            const u32 shift = addr & 3u;
            const u32 mem = Read32(addr & ~3u);
            const u32 cur = GetGprU32(d.rt);
            const u32 mask = 0x00FFFFFFu >> (shift * 8u);
            SetGprU32(d.rt, (cur & mask) | (mem << ((3u - shift) * 8u)));
            return true;
        }
        case mips::Opcode::Lwr: {
            const GuestAddress addr = GetGprU32(d.rs) + static_cast<u32>(d.imm);
            const u32 shift = addr & 3u;
            const u32 mem = Read32(addr & ~3u);
            const u32 cur = GetGprU32(d.rt);
            const u32 mask = (shift == 0) ? 0u : (0xFFFFFF00u << ((3u - shift) * 8u));
            SetGprU32(d.rt, (cur & mask) | (mem >> (shift * 8u)));
            return true;
        }
        case mips::Opcode::Swl: {
            const GuestAddress addr = GetGprU32(d.rs) + static_cast<u32>(d.imm);
            const u32 shift = addr & 3u;
            const GuestAddress aligned = addr & ~3u;
            const u32 mem = Read32(aligned);
            const u32 reg = GetGprU32(d.rt);
            const u32 mask = (shift == 3u) ? 0u : (0xFFFFFF00u << (shift * 8u));
            Write32(aligned, (mem & mask) | (reg >> ((3u - shift) * 8u)));
            return true;
        }
        case mips::Opcode::Swr: {
            const GuestAddress addr = GetGprU32(d.rs) + static_cast<u32>(d.imm);
            const u32 shift = addr & 3u;
            const GuestAddress aligned = addr & ~3u;
            const u32 mem = Read32(aligned);
            const u32 reg = GetGprU32(d.rt);
            const u32 mask = 0x00FFFFFFu >> ((3u - shift) * 8u);
            Write32(aligned, (mem & mask) | (reg << (shift * 8u)));
            return true;
        }
        case mips::Opcode::Lwc1: {
            const u32 bits = Read32(GetGprU32(d.rs) + static_cast<u32>(d.imm));
            float f = 0.0f;
            std::memcpy(&f, &bits, 4);
            SetFpr(d.ft, f);
            return true;
        }
        case mips::Opcode::Swc1: {
            const float f = GetFpr(d.ft);
            u32 bits = 0;
            std::memcpy(&bits, &f, 4);
            Write32(GetGprU32(d.rs) + static_cast<u32>(d.imm), bits);
            return true;
        }
        // Branches & Jumps (record branch_pending_ for delay slot)
        case mips::Opcode::J:       schedule_branch(true, d.target, false); return true;
        case mips::Opcode::Jal:     SetGprU32(31, pc + 8); schedule_branch(true, d.target, false); return true;
        case mips::Opcode::Jr:      schedule_branch(true, GetGprU32(d.rs), false); return true;
        case mips::Opcode::Jalr: {
            const GuestAddress tgt = GetGprU32(d.rs);
            SetGprU32(d.rd, pc + 8);
            schedule_branch(true, tgt, false);
            return true;
        }
        case mips::Opcode::Beq:     schedule_branch(GetGprU64(d.rs) == GetGprU64(d.rt), d.target, false); return true;
        case mips::Opcode::Bne:     schedule_branch(GetGprU64(d.rs) != GetGprU64(d.rt), d.target, false); return true;
        case mips::Opcode::Blez:    schedule_branch(GetGprI64(d.rs) <= 0, d.target, false); return true;
        case mips::Opcode::Bgtz:    schedule_branch(GetGprI64(d.rs) > 0, d.target, false); return true;
        case mips::Opcode::Bltz:    schedule_branch(GetGprI64(d.rs) < 0, d.target, false); return true;
        case mips::Opcode::Bgez:    schedule_branch(GetGprI64(d.rs) >= 0, d.target, false); return true;
        case mips::Opcode::Bltzal: {
            const bool take = GetGprI64(d.rs) < 0;
            SetGprU32(31, pc + 8);
            schedule_branch(take, d.target, false);
            return true;
        }
        case mips::Opcode::Bgezal: {
            const bool take = GetGprI64(d.rs) >= 0;
            SetGprU32(31, pc + 8);
            schedule_branch(take, d.target, false);
            return true;
        }
        case mips::Opcode::Beql:    schedule_branch(GetGprU64(d.rs) == GetGprU64(d.rt), d.target, true); return true;
        case mips::Opcode::Bnel:    schedule_branch(GetGprU64(d.rs) != GetGprU64(d.rt), d.target, true); return true;
        case mips::Opcode::Blezl:   schedule_branch(GetGprI64(d.rs) <= 0, d.target, true); return true;
        case mips::Opcode::Bgtzl:   schedule_branch(GetGprI64(d.rs) > 0, d.target, true); return true;
        case mips::Opcode::Bltzl:   schedule_branch(GetGprI64(d.rs) < 0, d.target, true); return true;
        case mips::Opcode::Bgezl:   schedule_branch(GetGprI64(d.rs) >= 0, d.target, true); return true;
        case mips::Opcode::Bltzall: {
            const bool take = GetGprI64(d.rs) < 0;
            SetGprU32(31, pc + 8);
            schedule_branch(take, d.target, true);
            return true;
        }
        case mips::Opcode::Bgezall: {
            const bool take = GetGprI64(d.rs) >= 0;
            SetGprU32(31, pc + 8);
            schedule_branch(take, d.target, true);
            return true;
        }
        case mips::Opcode::Bc1f:    schedule_branch(!fpu_cond_, d.target, false); return true;
        case mips::Opcode::Bc1t:    schedule_branch(fpu_cond_, d.target, false); return true;
        case mips::Opcode::Bc1fl:   schedule_branch(!fpu_cond_, d.target, true); return true;
        case mips::Opcode::Bc1tl:   schedule_branch(fpu_cond_, d.target, true); return true;
        // COP0
        case mips::Opcode::Mfc0:    SetGprU32(d.rt, GetCop0(d.rd)); return true;
        case mips::Opcode::Mtc0:    SetCop0(d.rd, GetGprU32(d.rt)); return true;
        case mips::Opcode::Eret:
            branch_pending_ = false;
            in_delay_slot_ = false;
            pc_ = cop0_[kCop0Epc];
            return true;
        // COP1
        case mips::Opcode::Mtc1:    ExecMtc1(d.rt, d.fs); return true;
        case mips::Opcode::Mfc1:    ExecMfc1(d.rt, d.fs); return true;
        case mips::Opcode::Ctc1:    SetCop1Ctrl(d.fs, GetGprU32(d.rt)); return true;
        case mips::Opcode::Cfc1:    SetGprU32(d.rt, GetCop1Ctrl(d.fs)); return true;
        case mips::Opcode::AddS:    SetFpr(d.fd, GetFpr(d.fs) + GetFpr(d.ft)); return true;
        case mips::Opcode::SubS:    SetFpr(d.fd, GetFpr(d.fs) - GetFpr(d.ft)); return true;
        case mips::Opcode::MulS:    SetFpr(d.fd, GetFpr(d.fs) * GetFpr(d.ft)); return true;
        case mips::Opcode::DivS:    if (GetFpr(d.ft) != 0.0f) SetFpr(d.fd, GetFpr(d.fs) / GetFpr(d.ft)); return true;
        case mips::Opcode::SqrtS:   SetFpr(d.fd, std::sqrt(GetFpr(d.ft))); return true;
        case mips::Opcode::AbsS:    SetFpr(d.fd, std::fabs(GetFpr(d.fs))); return true;
        case mips::Opcode::NegS:    SetFpr(d.fd, -GetFpr(d.fs)); return true;
        case mips::Opcode::MovS:    SetFpr(d.fd, GetFpr(d.fs)); return true;
        case mips::Opcode::AddaS:   fpu_acc_ = GetFpr(d.fs) + GetFpr(d.ft); return true;
        case mips::Opcode::SubaS:   fpu_acc_ = GetFpr(d.fs) - GetFpr(d.ft); return true;
        case mips::Opcode::MulaS:   fpu_acc_ = GetFpr(d.fs) * GetFpr(d.ft); return true;
        case mips::Opcode::MaddS:   SetFpr(d.fd, fpu_acc_ + GetFpr(d.fs) * GetFpr(d.ft)); return true;
        case mips::Opcode::MsubS:   SetFpr(d.fd, fpu_acc_ - GetFpr(d.fs) * GetFpr(d.ft)); return true;
        case mips::Opcode::MaddaS:  fpu_acc_ = fpu_acc_ + GetFpr(d.fs) * GetFpr(d.ft); return true;
        case mips::Opcode::MsubaS:  fpu_acc_ = fpu_acc_ - GetFpr(d.fs) * GetFpr(d.ft); return true;
        case mips::Opcode::MaxS:    SetFpr(d.fd, GetFpr(d.fs) > GetFpr(d.ft) ? GetFpr(d.fs) : GetFpr(d.ft)); return true;
        case mips::Opcode::MinS:    SetFpr(d.fd, GetFpr(d.fs) < GetFpr(d.ft) ? GetFpr(d.fs) : GetFpr(d.ft)); return true;
        case mips::Opcode::CvtSW: {
            i32 iv = 0;
            const float f = GetFpr(d.fs);
            std::memcpy(&iv, &f, 4);
            SetFpr(d.fd, static_cast<float>(iv));
            return true;
        }
        case mips::Opcode::CvtWS: {
            const i32 iv = static_cast<i32>(GetFpr(d.fs));
            float f = 0.0f;
            std::memcpy(&f, &iv, 4);
            SetFpr(d.fd, f);
            return true;
        }
        case mips::Opcode::CEqS:    SetFpuCond(GetFpr(d.fs) == GetFpr(d.ft)); return true;
        case mips::Opcode::CLtS:    SetFpuCond(GetFpr(d.fs) < GetFpr(d.ft)); return true;
        case mips::Opcode::CLeS:    SetFpuCond(GetFpr(d.fs) <= GetFpr(d.ft)); return true;
        // MMI
        case mips::Opcode::Paddb:   ExecMmiPaddb(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Paddh:   ExecMmiPaddh(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Paddw:   ExecMmiPaddw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Padduw:  ExecMmiPadduw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psubb:   ExecMmiPsubb(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psubh:   ExecMmiPsubh(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psubw:   ExecMmiPsubw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psubuw:  ExecMmiPsubuw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pmaxw:   ExecMmiPmaxw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pminw:   ExecMmiPminw(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pand:    ExecMmiPand(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Por:     ExecMmiPor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pxor:    ExecMmiPxor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pnor:    ExecMmiPnor(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pcpyld:  ExecMmiPcpyld(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pcpyud:  ExecMmiPcpyud(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Pcpyh:   ExecMmiPcpyh(d.rd, d.rt); return true;
        case mips::Opcode::Pcgtw:   ExecMmiCmp(d.rd, d.rs, d.rt, 0); return true;
        case mips::Opcode::Pcgth:   ExecMmiCmp(d.rd, d.rs, d.rt, 1); return true;
        case mips::Opcode::Pcgtb:   ExecMmiCmp(d.rd, d.rs, d.rt, 2); return true;
        case mips::Opcode::Pceqw:   ExecMmiCmp(d.rd, d.rs, d.rt, 3); return true;
        case mips::Opcode::Pceqh:   ExecMmiCmp(d.rd, d.rs, d.rt, 4); return true;
        case mips::Opcode::Pceqb:   ExecMmiCmp(d.rd, d.rs, d.rt, 5); return true;
        case mips::Opcode::Pmaxh:   ExecMmiCmp(d.rd, d.rs, d.rt, 6); return true;
        case mips::Opcode::Pminh:   ExecMmiCmp(d.rd, d.rs, d.rt, 7); return true;
        case mips::Opcode::Paddsw:  ExecMmiSat(d.rd, d.rs, d.rt, 0); return true;
        case mips::Opcode::Psubsw:  ExecMmiSat(d.rd, d.rs, d.rt, 1); return true;
        case mips::Opcode::Paddsh:  ExecMmiSat(d.rd, d.rs, d.rt, 2); return true;
        case mips::Opcode::Psubsh:  ExecMmiSat(d.rd, d.rs, d.rt, 3); return true;
        case mips::Opcode::Paddsb:  ExecMmiSat(d.rd, d.rs, d.rt, 4); return true;
        case mips::Opcode::Psubsb:  ExecMmiSat(d.rd, d.rs, d.rt, 5); return true;
        case mips::Opcode::Padduh:  ExecMmiUsat(d.rd, d.rs, d.rt, 0); return true;
        case mips::Opcode::Psubuh:  ExecMmiUsat(d.rd, d.rs, d.rt, 1); return true;
        case mips::Opcode::Paddub:  ExecMmiUsat(d.rd, d.rs, d.rt, 2); return true;
        case mips::Opcode::Psubub:  ExecMmiUsat(d.rd, d.rs, d.rt, 3); return true;
        case mips::Opcode::Pextlw:  ExecMmiExt(d.rd, d.rs, d.rt, 0); return true;
        case mips::Opcode::Pextlh:  ExecMmiExt(d.rd, d.rs, d.rt, 1); return true;
        case mips::Opcode::Pextlb:  ExecMmiExt(d.rd, d.rs, d.rt, 2); return true;
        case mips::Opcode::Pextuw:  ExecMmiExt(d.rd, d.rs, d.rt, 3); return true;
        case mips::Opcode::Pextuh:  ExecMmiExt(d.rd, d.rs, d.rt, 4); return true;
        case mips::Opcode::Pextub:  ExecMmiExt(d.rd, d.rs, d.rt, 5); return true;
        case mips::Opcode::Ppacw:   ExecMmiPac(d.rd, d.rs, d.rt, 0); return true;
        case mips::Opcode::Ppach:   ExecMmiPac(d.rd, d.rs, d.rt, 1); return true;
        case mips::Opcode::Ppacb:   ExecMmiPac(d.rd, d.rs, d.rt, 2); return true;
        case mips::Opcode::Qfsrv:   ExecMmiQfsrv(d.rd, d.rs, d.rt); return true;
        case mips::Opcode::Psllh:   ExecMmiShift(d.rd, d.rt, d.sa, 0); return true;
        case mips::Opcode::Psrlh:   ExecMmiShift(d.rd, d.rt, d.sa, 1); return true;
        case mips::Opcode::Psrah:   ExecMmiShift(d.rd, d.rt, d.sa, 2); return true;
        case mips::Opcode::Psllw:   ExecMmiShift(d.rd, d.rt, d.sa, 3); return true;
        case mips::Opcode::Psrlw:   ExecMmiShift(d.rd, d.rt, d.sa, 4); return true;
        case mips::Opcode::Psraw:   ExecMmiShift(d.rd, d.rt, d.sa, 5); return true;
        case mips::Opcode::Syscall: HandleSyscall(pc); return true;
        case mips::Opcode::Break:   HandleBreak(pc); return true;
        default:
            HandleUnsupported(pc, raw);
            return false;
    }
}

std::size_t EeRuntime::RunInterpreter(
    GuestAddress start_pc,
    std::size_t max_steps,
    GuestAddress sentinel_ra) {
    ClearBranchState();
    pc_ = start_pc;
    std::size_t steps = 0;

    while (steps < max_steps) {
        if (pc_ == sentinel_ra) {
            break;
        }
        const GuestAddress cur_pc = pc_;
        const u32 raw = Read32(cur_pc);
        const bool pending_before = branch_pending_;
        const GuestAddress target_before = branch_target_;

        if (!StepInterpreter(cur_pc, raw)) {
            break;
        }
        ++steps;

        if (pending_before) {
            // We just finished executing the delay slot instruction.
            branch_pending_ = false;
            in_delay_slot_ = false;
            pc_ = target_before;
            continue;
        }

        if (nullify_delay_slot_) {
            // Branch-likely was NOT taken; skip its delay slot.
            nullify_delay_slot_ = false;
            pc_ = cur_pc + 8;
            continue;
        }

        // ERET sets pc_ directly without branch_pending_
        if (raw == 0x42000018u) {
            continue;
        }

        pc_ = cur_pc + 4;
    }

    return steps;
}


EeSnapshot EeRuntime::SaveState(bool include_ram) const {
    EeSnapshot snap;
    snap.version = 1;
    snap.mode = mode_;
    snap.gpr = gpr_;
    snap.cop0 = cop0_;
    snap.cop1_ctrl = cop1_ctrl_;
    snap.fpr = fpr_;
    snap.fpu_acc = fpu_acc_;
    snap.fpu_cond = fpu_cond_;
    snap.interrupts_enabled = interrupts_enabled_;
    snap.hi = hi_;
    snap.lo = lo_;
    snap.hi1 = hi1_;
    snap.lo1 = lo1_;
    snap.sa = sa_;
    snap.pc = pc_;
    snap.branch_pending = branch_pending_;
    snap.in_delay_slot = in_delay_slot_;
    snap.nullify_delay_slot = nullify_delay_slot_;
    snap.branch_target = branch_target_;
    snap.scratchpad = scratchpad_;
    if (include_ram) {
        snap.main_ram = main_ram_;
    }
    return snap;
}

bool EeRuntime::LoadState(const EeSnapshot& snap) {
    if (snap.version != 1) return false;
    if (!snap.main_ram.empty() && snap.main_ram.size() != main_ram_.size()) {
        return false;
    }
    mode_ = snap.mode;
    gpr_ = snap.gpr;
    gpr_[0] = Reg128{};
    cop0_ = snap.cop0;
    cop1_ctrl_ = snap.cop1_ctrl;
    fpr_ = snap.fpr;
    fpu_acc_ = snap.fpu_acc;
    fpu_cond_ = snap.fpu_cond;
    interrupts_enabled_ = snap.interrupts_enabled;
    hi_ = snap.hi;
    lo_ = snap.lo;
    hi1_ = snap.hi1;
    lo1_ = snap.lo1;
    sa_ = snap.sa;
    pc_ = snap.pc;
    branch_pending_ = snap.branch_pending;
    in_delay_slot_ = snap.in_delay_slot;
    nullify_delay_slot_ = snap.nullify_delay_slot;
    branch_target_ = snap.branch_target;
    scratchpad_ = snap.scratchpad;
    if (!snap.main_ram.empty()) {
        main_ram_ = snap.main_ram;
    }
    return true;
}


Reg128 EeRuntime::GetCop2Vf(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) {
        return Reg128{0ull, 0x3F80000000000000ull};  // VF00 = {0,0,0,1.0f}
    }
    return cop2_vf_[reg];
}

void EeRuntime::SetCop2Vf(u8 reg, Reg128 val) noexcept {
    if (reg == 0 || reg >= 32) return;
    cop2_vf_[reg] = val;
}

u32 EeRuntime::GetCop2Ctrl(u8 reg) const noexcept {
    if (reg == 0 || reg >= 32) return 0u;  // VI00 hardwired to 0
    return cop2_ctrl_[reg];
}

void EeRuntime::SetCop2Ctrl(u8 reg, u32 val) noexcept {
    if (reg == 0 || reg >= 32) return;
    cop2_ctrl_[reg] = (reg < 16) ? (val & 0xFFFFu) : val;
}

// MIPS64 little-endian unaligned doubleword load left (LDL)
void EeRuntime::ExecLdl(u8 rt, GuestAddress addr) noexcept {
    if (rt == 0) return;
    const u32 shift = (addr & 7u) * 8u;
    const u64 mem = Read64(addr & ~7u);
    const u64 reg = GetGprU64(rt);
    const u64 mask = (shift == 56) ? 0ull : (0x00FFFFFFFFFFFFFFull >> shift);
    const u64 merged = (reg & mask) | (mem << (56u - shift));
    SetGprU64(rt, merged);
}

// MIPS64 little-endian unaligned doubleword load right (LDR)
void EeRuntime::ExecLdr(u8 rt, GuestAddress addr) noexcept {
    if (rt == 0) return;
    const u32 shift = (addr & 7u) * 8u;
    const u64 mem = Read64(addr & ~7u);
    const u64 reg = GetGprU64(rt);
    const u64 mask = (shift == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << (64u - shift));
    const u64 merged = (reg & mask) | (mem >> shift);
    SetGprU64(rt, merged);
}

// MIPS64 little-endian unaligned doubleword store left (SDL)
void EeRuntime::ExecSdl(u8 rt, GuestAddress addr) noexcept {
    const u32 shift = (addr & 7u) * 8u;
    const GuestAddress aligned = addr & ~7u;
    const u64 mem = Read64(aligned);
    const u64 reg = GetGprU64(rt);
    const u64 mask = (shift == 56u) ? 0ull : (0xFFFFFFFFFFFFFFFFull << (shift + 8u));
    const u64 val = (mem & mask) | (reg >> (56u - shift));
    Write64(aligned, val);
}

// MIPS64 little-endian unaligned doubleword store right (SDR)
void EeRuntime::ExecSdr(u8 rt, GuestAddress addr) noexcept {
    const u32 shift = (addr & 7u) * 8u;
    const GuestAddress aligned = addr & ~7u;
    const u64 mem = Read64(aligned);
    const u64 reg = GetGprU64(rt);
    const u64 mask = (shift == 0u) ? 0ull : ((1ull << shift) - 1ull);
    const u64 val = (mem & mask) | (reg << shift);
    Write64(aligned, val);
}

// R5900 REGIMM rt=0x18: MTSAB rs, imm (byte shift amount into SA register)
void EeRuntime::ExecMtsab(u8 rs, i16 imm) noexcept {
    const u32 v = static_cast<u32>(GetGprU64(rs) & 0xFu);
    const u32 i = static_cast<u32>(static_cast<i32>(imm)) & 0xFu;
    sa_ = ((v ^ i) & 0xFu) * 8u;
}

// R5900 REGIMM rt=0x19: MTSAH rs, imm (halfword shift amount into SA register)
void EeRuntime::ExecMtsah(u8 rs, i16 imm) noexcept {
    const u32 v = static_cast<u32>(GetGprU64(rs) & 0x7u);
    const u32 i = static_cast<u32>(static_cast<i32>(imm)) & 0x7u;
    sa_ = ((v ^ i) & 0x7u) * 16u;
}

void EeRuntime::ExecQmfc2(u8 rt, u8 fs) noexcept {
    if (rt == 0) return;
    SetGpr128(rt, GetCop2Vf(fs));
}

void EeRuntime::ExecQmtc2(u8 rt, u8 fs) noexcept {
    SetCop2Vf(fs, GetGpr128(rt));
}

void EeRuntime::ExecCfc2(u8 rt, u8 fs) noexcept {
    if (rt == 0) return;
    SetGprU32(rt, GetCop2Ctrl(fs));
}

void EeRuntime::ExecCtc2(u8 rt, u8 fs) noexcept {
    SetCop2Ctrl(fs, GetGprU32(rt));
}

void EeRuntime::ExecLqc2(u8 ft, GuestAddress addr) noexcept {
    SetCop2Vf(ft, Read128(addr & ~0xFu));
}

void EeRuntime::ExecSqc2(u8 ft, GuestAddress addr) noexcept {
    Write128(addr & ~0xFu, GetCop2Vf(ft));
}

void EeRuntime::ExecVu0MacroVec(u8 fd, u8 fs, u8 ft, u8 dest, u8 op) noexcept {
    if (fd == 0) return;  // VF00 is hardwired to {0, 0, 0, 1.0f}
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    Reg128 out_reg = GetCop2Vf(fd);
    float a[4]{}, b[4]{}, out[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    std::memcpy(out, &out_reg, sizeof(out));
    // PS2 dest mask bits: bit3=x(lane0), bit2=y(lane1), bit1=z(lane2), bit0=w(lane3)
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        const float fa = a[lane];
        const float fb = b[lane];
        switch (op) {
            case 0: out[lane] = fa + fb; break;
            case 1: out[lane] = fa - fb; break;
            case 2: out[lane] = fa * fb; break;
            case 3: out[lane] = (fa > fb) ? fa : fb; break;
            case 4: out[lane] = (fa < fb) ? fa : fb; break;
            default: break;
        }
    }
    std::memcpy(&out_reg, out, sizeof(out));
    SetCop2Vf(fd, out_reg);
}

void EeRuntime::ExecVu0MacroBc(u8 fd, u8 fs, u8 ft, u8 dest, u8 op, u8 bc) noexcept {
    if (fd == 0) return;  // VF00 is hardwired to {0, 0, 0, 1.0f}
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    Reg128 out_reg = GetCop2Vf(fd);
    float a[4]{}, b[4]{}, out[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    std::memcpy(out, &out_reg, sizeof(out));
    const float bc_val = b[bc & 3u];
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        switch (op) {
            case 0: out[lane] = a[lane] + bc_val; break;
            case 1: out[lane] = a[lane] - bc_val; break;
            case 2: out[lane] = a[lane] * bc_val; break;
            default: break;
        }
    }
    std::memcpy(&out_reg, out, sizeof(out));
    SetCop2Vf(fd, out_reg);
}

void EeRuntime::ExecVu0MacroAccBc(u8 fs, u8 ft, u8 dest, u8 op, u8 bc) noexcept {
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    float a[4]{}, b[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    const float bc_val = b[bc & 3u];
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        switch (op) {
            case 0: vu0_acc_[lane] = a[lane] * bc_val; break;                    // VMULAbc
            case 1: vu0_acc_[lane] = vu0_acc_[lane] + a[lane] * bc_val; break;   // VMADDAbc
            default: break;
        }
    }
}

void EeRuntime::ExecVu0MacroMaddBc(u8 fd, u8 fs, u8 ft, u8 dest, u8 bc) noexcept {
    if (fd == 0) return;
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    Reg128 out_reg = GetCop2Vf(fd);
    float a[4]{}, b[4]{}, out[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    std::memcpy(out, &out_reg, sizeof(out));
    const float bc_val = b[bc & 3u];
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        out[lane] = vu0_acc_[lane] + a[lane] * bc_val;
    }
    std::memcpy(&out_reg, out, sizeof(out));
    SetCop2Vf(fd, out_reg);
}

void EeRuntime::ExecVu0MacroQOp(u8 fd, u8 fs, u8 dest, u8 op) noexcept {
    if (fd == 0) return;
    const Reg128 a_reg = GetCop2Vf(fs);
    Reg128 out_reg = GetCop2Vf(fd);
    float a[4]{}, out[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(out, &out_reg, sizeof(out));
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        out[lane] = (op == 0) ? (a[lane] + vu0_q_) : (a[lane] * vu0_q_);
    }
    std::memcpy(&out_reg, out, sizeof(out));
    SetCop2Vf(fd, out_reg);
}

void EeRuntime::ExecVu0MacroOpMula(u8 fs, u8 ft, u8 dest) noexcept {
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    float a[4]{}, b[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    if (dest & 0x8u) vu0_acc_[0] = a[1] * b[2];
    if (dest & 0x4u) vu0_acc_[1] = a[2] * b[0];
    if (dest & 0x2u) vu0_acc_[2] = a[0] * b[1];
}

void EeRuntime::ExecVu0MacroOpMum(u8 fd, u8 fs, u8 ft, u8 dest) noexcept {
    if (fd == 0) return;
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    Reg128 out_reg = GetCop2Vf(fd);
    float a[4]{}, b[4]{}, out[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    std::memcpy(out, &out_reg, sizeof(out));
    if (dest & 0x8u) out[0] = vu0_acc_[0] - a[1] * b[2];
    if (dest & 0x4u) out[1] = vu0_acc_[1] - a[2] * b[0];
    if (dest & 0x2u) out[2] = vu0_acc_[2] - a[0] * b[1];
    std::memcpy(&out_reg, out, sizeof(out));
    SetCop2Vf(fd, out_reg);
}

void EeRuntime::ExecVu0MacroUnary(u8 ft, u8 fs, u8 dest, u8 op) noexcept {
    if (ft == 0) return;
    const Reg128 a_reg = GetCop2Vf(fs);
    Reg128 out_reg = GetCop2Vf(ft);
    float a[4]{};
    u32 out_u[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(out_u, &out_reg, sizeof(out_u));
    for (int lane = 0; lane < 4; ++lane) {
        if (((dest >> (3 - lane)) & 1u) == 0u) continue;
        if (op == 0) {
            const float v = std::fabs(a[lane]);
            std::memcpy(&out_u[lane], &v, sizeof(v));
        } else {
            const float v = a[lane];
            i32 iv = 0;
            if (v >= 2147483647.0f) iv = 2147483647;
            else if (v <= -2147483648.0f) iv = static_cast<i32>(-2147483648LL);
            else iv = static_cast<i32>(v);
            std::memcpy(&out_u[lane], &iv, sizeof(iv));
        }
    }
    std::memcpy(&out_reg, out_u, sizeof(out_reg));
    SetCop2Vf(ft, out_reg);
}

void EeRuntime::ExecVu0MacroQ(u8 fs, u8 ft, u8 fsf, u8 ftf, u8 op) noexcept {
    const Reg128 a_reg = GetCop2Vf(fs);
    const Reg128 b_reg = GetCop2Vf(ft);
    float a[4]{}, b[4]{};
    std::memcpy(a, &a_reg, sizeof(a));
    std::memcpy(b, &b_reg, sizeof(b));
    const float num = a[fsf & 3u];
    const float den = b[ftf & 3u];
    switch (op) {
        case 0: vu0_q_ = (den == 0.0f) ? 0.0f : (num / den); break;                         // VDIV
        case 1: vu0_q_ = std::sqrt(std::fabs(den)); break;                                  // VSQRT
        case 2: vu0_q_ = (den == 0.0f) ? 0.0f : (num / std::sqrt(std::fabs(den))); break;   // VRSQRT
        default: break;
    }
}

void EeRuntime::ExecMmiExt(u8 rd, u8 rs, u8 rt, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u8 ab[16]{}, bb[16]{}, ob[16]{};
    std::memcpy(ab, &a, 16);
    std::memcpy(bb, &b, 16);
    if (subop == 0) {  // PEXTLW: rt[0], rs[0], rt[1], rs[1]
        std::memcpy(ob + 0,  bb + 0, 4); std::memcpy(ob + 4,  ab + 0, 4);
        std::memcpy(ob + 8,  bb + 4, 4); std::memcpy(ob + 12, ab + 4, 4);
    } else if (subop == 1) {  // PEXTLH
        for (int i = 0; i < 4; ++i) {
            std::memcpy(ob + i * 4,     bb + i * 2, 2);
            std::memcpy(ob + i * 4 + 2, ab + i * 2, 2);
        }
    } else if (subop == 2) {  // PEXTLB
        for (int i = 0; i < 8; ++i) { ob[i * 2] = bb[i]; ob[i * 2 + 1] = ab[i]; }
    } else if (subop == 3) {  // PEXTUW
        std::memcpy(ob + 0,  bb + 8,  4); std::memcpy(ob + 4,  ab + 8,  4);
        std::memcpy(ob + 8,  bb + 12, 4); std::memcpy(ob + 12, ab + 12, 4);
    } else if (subop == 4) {  // PEXTUH
        for (int i = 0; i < 4; ++i) {
            std::memcpy(ob + i * 4,     bb + 8 + i * 2, 2);
            std::memcpy(ob + i * 4 + 2, ab + 8 + i * 2, 2);
        }
    } else if (subop == 5) {  // PEXTUB
        for (int i = 0; i < 8; ++i) { ob[i * 2] = bb[8 + i]; ob[i * 2 + 1] = ab[8 + i]; }
    }
    Reg128 out{};
    std::memcpy(&out, ob, 16);
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiPac(u8 rd, u8 rs, u8 rt, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    u8 ab[16]{}, bb[16]{}, ob[16]{};
    std::memcpy(ab, &a, 16);
    std::memcpy(bb, &b, 16);
    if (subop == 0) {  // PPACW
        std::memcpy(ob + 0,  bb + 0, 4); std::memcpy(ob + 4,  bb + 8, 4);
        std::memcpy(ob + 8,  ab + 0, 4); std::memcpy(ob + 12, ab + 8, 4);
    } else if (subop == 1) {  // PPACH
        for (int i = 0; i < 4; ++i) {
            std::memcpy(ob + i * 2,     bb + i * 4, 2);
            std::memcpy(ob + 8 + i * 2, ab + i * 4, 2);
        }
    } else if (subop == 2) {  // PPACB
        for (int i = 0; i < 8; ++i) { ob[i] = bb[i * 2]; ob[8 + i] = ab[i * 2]; }
    }
    Reg128 out{};
    std::memcpy(&out, ob, 16);
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiCmp(u8 rd, u8 rs, u8 rt, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    Reg128 out{};
    if (subop == 0 || subop == 3) {  // PCGTW / PCEQW
        i32 av[4]{}, bv[4]{};
        u32 ov[4]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 4; ++i) {
            const bool c = (subop == 0) ? (av[i] > bv[i]) : (av[i] == bv[i]);
            ov[i] = c ? 0xFFFFFFFFu : 0u;
        }
        std::memcpy(&out, ov, 16);
    } else if (subop == 1 || subop == 4 || subop == 6 || subop == 7) {  // PCGTH / PCEQH / PMAXH / PMINH
        i16 av[8]{}, bv[8]{}, ov[8]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 8; ++i) {
            if (subop == 1) ov[i] = (av[i] > bv[i]) ? static_cast<i16>(-1) : static_cast<i16>(0);
            else if (subop == 4) ov[i] = (av[i] == bv[i]) ? static_cast<i16>(-1) : static_cast<i16>(0);
            else if (subop == 6) ov[i] = (av[i] > bv[i]) ? av[i] : bv[i];
            else ov[i] = (av[i] < bv[i]) ? av[i] : bv[i];
        }
        std::memcpy(&out, ov, 16);
    } else {  // PCGTB / PCEQB
        i8 av[16]{}, bv[16]{};
        u8 ov[16]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 16; ++i) {
            const bool c = (subop == 2) ? (av[i] > bv[i]) : (av[i] == bv[i]);
            ov[i] = c ? 0xFFu : 0u;
        }
        std::memcpy(&out, ov, 16);
    }
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiSat(u8 rd, u8 rs, u8 rt, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    Reg128 out{};
    auto clamp_i64 = [](i64 v, i64 lo, i64 hi) -> i64 { return v < lo ? lo : (v > hi ? hi : v); };
    if (subop == 0 || subop == 1) {  // PADDSW / PSUBSW
        i32 av[4]{}, bv[4]{}, ov[4]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 4; ++i) {
            const i64 r = (subop == 0) ? (i64(av[i]) + i64(bv[i])) : (i64(av[i]) - i64(bv[i]));
            ov[i] = static_cast<i32>(clamp_i64(r, -2147483648LL, 2147483647LL));
        }
        std::memcpy(&out, ov, 16);
    } else if (subop == 2 || subop == 3) {  // PADDSH / PSUBSH
        i16 av[8]{}, bv[8]{}, ov[8]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 8; ++i) {
            const i64 r = (subop == 2) ? (i64(av[i]) + i64(bv[i])) : (i64(av[i]) - i64(bv[i]));
            ov[i] = static_cast<i16>(clamp_i64(r, -32768LL, 32767LL));
        }
        std::memcpy(&out, ov, 16);
    } else {  // PADDSB / PSUBSB
        i8 av[16]{}, bv[16]{}, ov[16]{};
        std::memcpy(av, &a, 16); std::memcpy(bv, &b, 16);
        for (int i = 0; i < 16; ++i) {
            const i64 r = (subop == 4) ? (i64(av[i]) + i64(bv[i])) : (i64(av[i]) - i64(bv[i]));
            ov[i] = static_cast<i8>(clamp_i64(r, -128LL, 127LL));
        }
        std::memcpy(&out, ov, 16);
    }
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiQfsrv(u8 rd, u8 rs, u8 rt) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);  // upper 128 bits
    const Reg128 b = GetGpr128(rt);  // lower 128 bits
    const u32 sh = sa_ & 0x7Fu;
    u8 bytes[32]{};
    std::memcpy(bytes, &b, 16);
    std::memcpy(bytes + 16, &a, 16);
    const u32 byte_sh = sh >> 3;
    const u32 bit_sh = sh & 7u;
    u8 ob[16]{};
    for (u32 i = 0; i < 16; ++i) {
        const u32 idx = i + byte_sh;
        const u8 lo_b = bytes[idx];
        const u8 hi_b = (idx + 1u < 32u) ? bytes[idx + 1u] : 0u;
        ob[i] = static_cast<u8>((bit_sh == 0u) ? lo_b : ((lo_b >> bit_sh) | (hi_b << (8u - bit_sh))));
    }
    Reg128 out{};
    std::memcpy(&out, ob, 16);
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiShift(u8 rd, u8 rt, u8 sa, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 b = GetGpr128(rt);
    Reg128 out{};
    if (subop < 3) {  // halfword shifts (sa & 0xF)
        const u32 sh = sa & 0xFu;
        u16 bv[8]{}, ov[8]{};
        std::memcpy(bv, &b, 16);
        for (int i = 0; i < 8; ++i) {
            if (subop == 0) ov[i] = static_cast<u16>(bv[i] << sh);
            else if (subop == 1) ov[i] = static_cast<u16>(bv[i] >> sh);
            else ov[i] = static_cast<u16>(static_cast<i16>(bv[i]) >> sh);
        }
        std::memcpy(&out, ov, 16);
    } else {  // word shifts (sa & 0x1F)
        const u32 sh = sa & 0x1Fu;
        u32 bv[4]{}, ov[4]{};
        std::memcpy(bv, &b, 16);
        for (int i = 0; i < 4; ++i) {
            if (subop == 3) ov[i] = bv[i] << sh;
            else if (subop == 4) ov[i] = bv[i] >> sh;
            else ov[i] = static_cast<u32>(static_cast<i32>(bv[i]) >> sh);
        }
        std::memcpy(&out, ov, 16);
    }
    SetGpr128(rd, out);
}

void EeRuntime::ExecMmiUsat(u8 rd, u8 rs, u8 rt, u8 subop) noexcept {
    if (rd == 0) return;
    const Reg128 a = GetGpr128(rs);
    const Reg128 b = GetGpr128(rt);
    Reg128 out{};
    if (subop == 0 || subop == 1) {  // PADDUH / PSUBUH
        u16 av[8]{}, bv[8]{}, ov[8]{};
        std::memcpy(av, &a, 16);
        std::memcpy(bv, &b, 16);
        for (int i = 0; i < 8; ++i) {
            if (subop == 0) {
                const u32 s = static_cast<u32>(av[i]) + static_cast<u32>(bv[i]);
                ov[i] = static_cast<u16>(s > 0xFFFFu ? 0xFFFFu : s);
            } else {
                ov[i] = static_cast<u16>(av[i] > bv[i] ? (av[i] - bv[i]) : 0u);
            }
        }
        std::memcpy(&out, ov, 16);
    } else {  // PADDUB / PSUBUB
        u8 av[16]{}, bv[16]{}, ov[16]{};
        std::memcpy(av, &a, 16);
        std::memcpy(bv, &b, 16);
        for (int i = 0; i < 16; ++i) {
            if (subop == 2) {
                const u32 s = static_cast<u32>(av[i]) + static_cast<u32>(bv[i]);
                ov[i] = static_cast<u8>(s > 0xFFu ? 0xFFu : s);
            } else {
                ov[i] = static_cast<u8>(av[i] > bv[i] ? (av[i] - bv[i]) : 0u);
            }
        }
        std::memcpy(&out, ov, 16);
    }
    SetGpr128(rd, out);
}

}  // namespace ps2sdk::ee
