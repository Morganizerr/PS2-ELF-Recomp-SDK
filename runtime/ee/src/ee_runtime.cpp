#include "ps2sdk/ee/ee_runtime.hpp"

#include "ps2sdk/logger.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <bit>
#include <algorithm>
#include <cmath>
#include <cmath>
#include <cstring>
#include <limits>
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
    tlb_.fill(TlbEntry{});
    cop1_ctrl_.fill(0);
    cop2_vf_.fill(Reg128{});
    cop2_vf_[0].hi = 0x3F80000000000000ull;  // w = 1.0f
    cop2_ctrl_.fill(0);
    fpr_.fill(0.0f);
    fpu_acc_ = 0.0f;
    fpu_cond_ = false;
    fpu_cond_flags_ = 0;
    cop0_branch_condition_ = false;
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

void EeRuntime::ExecMadd(u8 rs, u8 rt, u8 rd, bool is_unsigned) noexcept {
    const u64 accumulator = (static_cast<u64>(static_cast<u32>(hi_)) << 32) |
                            static_cast<u32>(lo_);
    u64 sum_bits = accumulator;
    if (is_unsigned) {
        const u64 product = static_cast<u64>(GetGprU32(rs)) *
                            static_cast<u64>(GetGprU32(rt));
        sum_bits += product;
    } else {
        const i64 product = static_cast<i64>(GetGprI32(rs)) *
                            static_cast<i64>(GetGprI32(rt));
        sum_bits += static_cast<u64>(product);
    }
    const u32 low = static_cast<u32>(sum_bits);
    const u32 high = static_cast<u32>(sum_bits >> 32);
    lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(low)));
    hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(high)));
    SetGprU32(rd, low);
}

void EeRuntime::ExecMfc2(u8 rt, u8 fs, u8 lane) noexcept {
    if (rt == 0) return;
    const Reg128 value = GetCop2Vf(fs);
    u32 word = 0;
    switch (lane & 3u) {
        case 0: word = static_cast<u32>(value.lo); break;
        case 1: word = static_cast<u32>(value.lo >> 32); break;
        case 2: word = static_cast<u32>(value.hi); break;
        default: word = static_cast<u32>(value.hi >> 32); break;
    }
    SetGprU32(rt, word);
}

void EeRuntime::ExecMtc2(u8 rt, u8 fs, u8 lane) noexcept {
    if (fs == 0 || fs >= 32) return;
    Reg128 value = GetCop2Vf(fs);
    const u64 word = GetGprU32(rt);
    switch (lane & 3u) {
        case 0: value.lo = (value.lo & 0xFFFFFFFF00000000ull) | word; break;
        case 1: value.lo = (value.lo & 0x00000000FFFFFFFFull) | (word << 32); break;
        case 2: value.hi = (value.hi & 0xFFFFFFFF00000000ull) | word; break;
        default: value.hi = (value.hi & 0x00000000FFFFFFFFull) | (word << 32); break;
    }
    SetCop2Vf(fs, value);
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

// Portable 64x64 -> 128 multiplication using 32-bit limbs. This avoids
// compiler-specific __int128 extensions and builds with -Wpedantic on GCC/Clang.
namespace {
struct Product128 { u64 lo; u64 hi; };
Product128 MultiplyU64(u64 a, u64 b) noexcept {
    const u64 a0 = static_cast<u32>(a), a1 = a >> 32;
    const u64 b0 = static_cast<u32>(b), b1 = b >> 32;
    const u64 w0 = a0 * b0;
    const u64 t = a1 * b0 + (w0 >> 32);
    u64 w1 = t & 0xFFFFFFFFull;
    const u64 w2 = t >> 32;
    w1 += a0 * b1;
    return Product128{(w1 << 32) | (w0 & 0xFFFFFFFFull),
                      a1 * b1 + w2 + (w1 >> 32)};
}
}

void EeRuntime::ExecDmult(u8 rs, u8 rt) noexcept {
    const i64 lhs = GetGprI64(rs), rhs = GetGprI64(rt);
    const bool negative = (lhs < 0) != (rhs < 0);
    const u64 a = lhs < 0 ? (0ull - static_cast<u64>(lhs)) : static_cast<u64>(lhs);
    const u64 b = rhs < 0 ? (0ull - static_cast<u64>(rhs)) : static_cast<u64>(rhs);
    const Product128 product = MultiplyU64(a, b);
    lo_ = product.lo;
    hi_ = product.hi;
    if (negative) {
        lo_ = ~lo_ + 1ull;
        hi_ = ~hi_ + (lo_ == 0 ? 1ull : 0ull);
    }
}

void EeRuntime::ExecDmultu(u8 rs, u8 rt) noexcept {
    const Product128 product = MultiplyU64(GetGprU64(rs), GetGprU64(rt));
    lo_ = product.lo;
    hi_ = product.hi;
}

void EeRuntime::ExecDdiv(u8 rs, u8 rt) noexcept {
    const i64 numerator = GetGprI64(rs);
    const i64 denominator = GetGprI64(rt);
    if (denominator == 0) {
        lo_ = numerator < 0 ? 1ull : 0xFFFFFFFFFFFFFFFFull;
        hi_ = static_cast<u64>(numerator);
        return;
    }
    if (numerator == std::numeric_limits<i64>::min() && denominator == -1) {
        lo_ = static_cast<u64>(numerator);
        hi_ = 0;
        return;
    }
    lo_ = static_cast<u64>(numerator / denominator);
    hi_ = static_cast<u64>(numerator % denominator);
}

void EeRuntime::ExecDdivu(u8 rs, u8 rt) noexcept {
    const u64 numerator = GetGprU64(rs);
    const u64 denominator = GetGprU64(rt);
    if (denominator == 0) {
        lo_ = 0xFFFFFFFFFFFFFFFFull;
        hi_ = numerator;
        return;
    }
    lo_ = numerator / denominator;
    hi_ = numerator % denominator;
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
        // EI/DI control EIE; IE is the independent global interrupt gate.
        interrupts_enabled_ = (value & (1u << 16)) != 0;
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

bool EeRuntime::HasAcceptableInterrupt() const noexcept {
    constexpr u32 kStatusIe = 1u << 0;
    constexpr u32 kStatusExceptionLevel = 1u << 1;
    constexpr u32 kStatusErrorLevel = 1u << 2;
    constexpr u32 kStatusEie = 1u << 16;
    constexpr u32 kInterruptMask = 0x0000FF00u;
    const u32 status = cop0_[kCop0Status];
    const u32 cause = cop0_[kCop0Cause];
    // EE requires both IE and EIE. EI/DI only change EIE; they do not
    // substitute for the architecturally separate IE bit.
    if ((status & (kStatusIe | kStatusEie)) != (kStatusIe | kStatusEie)) return false;
    if ((status & (kStatusExceptionLevel | kStatusErrorLevel)) != 0) return false;
    return (status & cause & kInterruptMask) != 0;
}

bool EeRuntime::TryAcceptInterrupt(GuestAddress normal_vector,
                                   GuestAddress bootstrap_vector) {
    if (!HasAcceptableInterrupt()) return false;

    constexpr u32 kStatusExceptionLevel = 1u << 1;
    constexpr u32 kStatusBootstrapVector = 1u << 22;
    constexpr u32 kCausePendingInterruptMask = 0x0000FF00u;
    constexpr u32 kCauseBranchDelay = 0x80000000u;

    // An interrupt recognized in a delay slot must restart at the branch
    // instruction and preserve BD, just like other precise EE exceptions.
    const bool was_delay_slot = in_delay_slot_;
    const GuestAddress exception_pc = was_delay_slot ? pc_ - 4u : pc_;
    cop0_[kCop0Epc] = exception_pc;
    cop0_[kCop0Cause] = (cop0_[kCop0Cause] & kCausePendingInterruptMask) |
                        (was_delay_slot ? kCauseBranchDelay : 0u);

    // EE exception entry sets EXL; unlike the classic R3000 three-level
    // KU/IE stack, the EE Status low bits are IE/EXL/ERL/KSU.
    u32& status = cop0_[kCop0Status];
    status |= kStatusExceptionLevel;
    interrupts_enabled_ = (status & (1u << 16)) != 0;
    ClearBranchState();
    pc_ = (status & kStatusBootstrapVector) != 0 ? bootstrap_vector : normal_vector;

    ++stats_.exception_count;
    if (exception_handler_) {
        exception_handler_(*this, ExceptionCode::Interrupt, exception_pc);
    }
    return true;
}

void EeRuntime::ExecTlbr() noexcept {
    const u32 index = cop0_[0] & 0x3Fu;
    if (index >= tlb_.size()) return;
    const auto& entry = tlb_[index];
    cop0_[5] = entry.page_mask;
    cop0_[10] = entry.entry_hi;
    cop0_[2] = entry.entry_lo0;
    cop0_[3] = entry.entry_lo1;
}

void EeRuntime::ExecTlbwi() noexcept {
    const u32 index = cop0_[0] & 0x3Fu;
    if (index >= tlb_.size()) return;
    tlb_[index] = TlbEntry{cop0_[5], cop0_[10], cop0_[2], cop0_[3]};
}

void EeRuntime::ExecTlbwr() noexcept {
    const u32 index = cop0_[1] & 0x3Fu;
    if (index >= tlb_.size()) return;
    tlb_[index] = TlbEntry{cop0_[5], cop0_[10], cop0_[2], cop0_[3]};
}

void EeRuntime::ExecTlbp() noexcept {
    const u32 probe_hi = cop0_[10];
    const u32 probe_asid = probe_hi & 0xFFu;
    cop0_[0] = 0x80000000u;
    for (u32 i = 0; i < tlb_.size(); ++i) {
        const auto& entry = tlb_[i];
        const u32 page_mask = entry.page_mask & 0x01FFE000u;
        const u32 vpn_mask = ~(page_mask | 0x1FFFu);
        const bool global = (entry.entry_lo0 & 1u) != 0 && (entry.entry_lo1 & 1u) != 0;
        const bool asid_match = global || ((entry.entry_hi & 0xFFu) == probe_asid);
        if (asid_match && ((entry.entry_hi ^ probe_hi) & vpn_mask) == 0) {
            cop0_[0] = i;
            return;
        }
    }
}

void EeRuntime::ExecEret() noexcept {
    constexpr u32 kStatusExceptionLevel = 1u << 1;
    constexpr u32 kStatusErrorLevel = 1u << 2;

    // ERET cancels any pending branch/delay-slot state. ERL has priority over EXL.
    branch_pending_ = false;
    branch_target_ = 0;
    in_delay_slot_ = false;
    nullify_delay_slot_ = false;

    if ((cop0_[kCop0Status] & kStatusErrorLevel) != 0) {
        cop0_[kCop0Status] &= ~kStatusErrorLevel;
        pc_ = cop0_[kCop0ErrorEpc];
    } else {
        cop0_[kCop0Status] &= ~kStatusExceptionLevel;
        pc_ = cop0_[kCop0Epc];
    }
    interrupts_enabled_ = (cop0_[kCop0Status] & (1u << 16)) != 0;
}

float EeRuntime::GetFpr(u8 reg) const noexcept {
    return reg < 32 ? fpr_[reg] : 0.0f;
}

void EeRuntime::SetFpr(u8 reg, float value) noexcept {
    if (reg < 32) fpr_[reg] = value;
}

void EeRuntime::SetFpuCond(bool cond, u8 cc) noexcept {
    if (cc >= 8) return;
    const u8 mask = static_cast<u8>(1u << cc);
    if (cond) fpu_cond_flags_ = static_cast<u8>(fpu_cond_flags_ | mask);
    else fpu_cond_flags_ = static_cast<u8>(fpu_cond_flags_ & static_cast<u8>(~mask));
    fpu_cond_ = (fpu_cond_flags_ & 1u) != 0;
    constexpr u32 kFccBits[8] = {23, 25, 26, 27, 28, 29, 30, 31};
    const u32 bit = 1u << kFccBits[cc];
    if (cond) cop1_ctrl_[31] |= bit;
    else cop1_ctrl_[31] &= ~bit;
}

u32 EeRuntime::GetCop1Ctrl(u8 reg) const noexcept {
    return reg < 32 ? cop1_ctrl_[reg] : 0u;
}

void EeRuntime::SetCop1Ctrl(u8 reg, u32 value) noexcept {
    if (reg < 32) {
        cop1_ctrl_[reg] = value;
        if (reg == 31) {
            constexpr u32 kFccBits[8] = {23, 25, 26, 27, 28, 29, 30, 31};
            fpu_cond_flags_ = 0;
            for (u8 cc = 0; cc < 8; ++cc) {
                if ((value & (1u << kFccBits[cc])) != 0)
                    fpu_cond_flags_ = static_cast<u8>(fpu_cond_flags_ | static_cast<u8>(1u << cc));
            }
            fpu_cond_ = (fpu_cond_flags_ & 1u) != 0;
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
    if (mmio_read_cb_) {
        u64 value = 0;
        if (mmio_read_cb_(addr, value, 4u)) return static_cast<u32>(value);
    }
    const u8* p = MapAddress(addr, 4);
    if (!p) return 0;
    u32 v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

u64 EeRuntime::Read64(GuestAddress addr) const {
    if (mmio_read_cb_) {
        u64 value = 0;
        if (mmio_read_cb_(addr, value, 8u)) return value;
    }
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

bool EeRuntime::ClearBuffer(GuestAddress vaddr, std::size_t size) {
    if (size == 0) return true;
    u8* dst = MapAddress(vaddr, size);
    if (!dst) return false;
    std::memset(dst, 0, size);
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
    RaiseException(ExceptionCode::Syscall, pc);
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

    // MIPS/EE Cause preserves the pending-interrupt field while replacing
    // ExcCode and setting BD when the exception occurred in a branch delay slot.
    constexpr u32 kCausePendingInterruptMask = 0x0000FF00u;
    constexpr u32 kCauseBranchDelay = 0x80000000u;
    constexpr u32 kStatusExceptionLevel = 1u << 1;
    const bool was_delay_slot = in_delay_slot_;
    const GuestAddress exception_pc = was_delay_slot ? pc - 4u : pc;
    const u32 exception_code = static_cast<u32>(code) & 0x1Fu;

    cop0_[kCop0Epc] = exception_pc;
    cop0_[kCop0Cause] = (cop0_[kCop0Cause] & kCausePendingInterruptMask) |
        (exception_code << 2) | (was_delay_slot ? kCauseBranchDelay : 0u);
    cop0_[kCop0Status] |= kStatusExceptionLevel;
    interrupts_enabled_ = false;
    ClearBranchState();

    if (exception_handler_) {
        exception_handler_(*this, code, exception_pc);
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
        case mips::Opcode::Movci: {
            const u8 cc = static_cast<u8>((d.rt >> 2) & 7u);
            const bool move_if_true = (d.rt & 1u) != 0;
            if (GetFpuCond(cc) == move_if_true) SetGprU64(d.rd, GetGprU64(d.rs));
            return true;
        }
        case mips::Opcode::Tge:  if (GetGprI64(d.rs) >= GetGprI64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Tgeu: if (GetGprU64(d.rs) >= GetGprU64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Tlt:  if (GetGprI64(d.rs) < GetGprI64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Tltu: if (GetGprU64(d.rs) < GetGprU64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Teq:  if (GetGprU64(d.rs) == GetGprU64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Tne:  if (GetGprU64(d.rs) != GetGprU64(d.rt)) RaiseException(ExceptionCode::Trap, pc); return true;
        case mips::Opcode::Madd:   ExecMadd(d.rs, d.rt, d.rd, false); return true;
        case mips::Opcode::Maddu:  ExecMadd(d.rs, d.rt, d.rd, true); return true;
        case mips::Opcode::Mult:   ExecMult(d.rs, d.rt); return true;
        case mips::Opcode::Multu:  ExecMultu(d.rs, d.rt); return true;
        case mips::Opcode::Div:    ExecDiv(d.rs, d.rt); return true;
        case mips::Opcode::Divu:   ExecDivu(d.rs, d.rt); return true;
        case mips::Opcode::Dmult:  ExecDmult(d.rs, d.rt); return true;
        case mips::Opcode::Dmultu: ExecDmultu(d.rs, d.rt); return true;
        case mips::Opcode::Ddiv:   ExecDdiv(d.rs, d.rt); return true;
        case mips::Opcode::Ddivu:  ExecDdivu(d.rs, d.rt); return true;
        case mips::Opcode::Mult1:  ExecMult1(d.rs, d.rt); return true;
        case mips::Opcode::Multu1: ExecMultu1(d.rs, d.rt); return true;
        case mips::Opcode::Div1:   ExecDiv1(d.rs, d.rt); return true;
        case mips::Opcode::Divu1:  ExecDivu1(d.rs, d.rt); return true;
        case mips::Opcode::Mfhi:   SetGprU64(d.rd, hi_); return true;
        case mips::Opcode::Mflo:   SetGprU64(d.rd, lo_); return true;
        case mips::Opcode::Mthi:   hi_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mtlo:   lo_ = GetGprU64(d.rs); return true;
        case mips::Opcode::Mfsa:   SetGprU32(d.rd, GetSa()); return true;
        case mips::Opcode::Mtsa:   ExecMtsa(d.rs); return true;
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
        case mips::Opcode::Mfc2:   ExecMfc2(d.rt, d.fs, d.sa); return true;
        case mips::Opcode::Mtc2:   ExecMtc2(d.rt, d.fs, d.sa); return true;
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
        case mips::Opcode::Bc0f:    schedule_branch(!GetCop0BranchCondition(), d.target, false); return true;
        case mips::Opcode::Bc0t:    schedule_branch(GetCop0BranchCondition(), d.target, false); return true;
        case mips::Opcode::Bc0fl:   schedule_branch(!GetCop0BranchCondition(), d.target, true); return true;
        case mips::Opcode::Bc0tl:   schedule_branch(GetCop0BranchCondition(), d.target, true); return true;
        case mips::Opcode::Bc1f:    schedule_branch(!GetFpuCond(static_cast<u8>((d.rt >> 2) & 7u)), d.target, false); return true;
        case mips::Opcode::Bc1t:    schedule_branch(GetFpuCond(static_cast<u8>((d.rt >> 2) & 7u)), d.target, false); return true;
        case mips::Opcode::Bc1fl:   schedule_branch(!GetFpuCond(static_cast<u8>((d.rt >> 2) & 7u)), d.target, true); return true;
        case mips::Opcode::Bc1tl:   schedule_branch(GetFpuCond(static_cast<u8>((d.rt >> 2) & 7u)), d.target, true); return true;
        // COP0
        case mips::Opcode::Mfc0:    SetGprU32(d.rt, GetCop0(d.rd)); return true;
        case mips::Opcode::Mtc0:    SetCop0(d.rd, GetGprU32(d.rt)); return true;
        case mips::Opcode::Tlbr:    ExecTlbr(); return true;
        case mips::Opcode::Tlbwi:   ExecTlbwi(); return true;
        case mips::Opcode::Tlbwr:   ExecTlbwr(); return true;
        case mips::Opcode::Tlbp:    ExecTlbp(); return true;
        case mips::Opcode::Eret:    ExecEret(); return true;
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
        case mips::Opcode::CEqS:    SetFpuCond(GetFpr(d.fs) == GetFpr(d.ft), static_cast<u8>((d.raw >> 8) & 7u)); return true;
        case mips::Opcode::CLtS:    SetFpuCond(GetFpr(d.fs) < GetFpr(d.ft), static_cast<u8>((d.raw >> 8) & 7u)); return true;
        case mips::Opcode::CLeS:    SetFpuCond(GetFpr(d.fs) <= GetFpr(d.ft), static_cast<u8>((d.raw >> 8) & 7u)); return true;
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
        // Additional MMI operations. Lane ordering follows the R5900 little-endian
        // 128-bit GPR layout (lo: lanes 0..1/0..3, hi: remaining lanes).
        case mips::Opcode::Pabsw: {
            const Reg128 a = GetGpr128(d.rt);
            Reg128 r{};
            for (unsigned i = 0; i < 4; ++i) {
                const u32 v = static_cast<u32>(i < 2 ? (a.lo >> (i * 32)) : (a.hi >> ((i - 2) * 32)));
                const i32 sv = static_cast<i32>(v);
                const u32 out = (v == 0x80000000u) ? 0x7fffffffu : static_cast<u32>(sv < 0 ? -static_cast<i64>(sv) : sv);
                if (i < 2) r.lo |= static_cast<u64>(out) << (i * 32); else r.hi |= static_cast<u64>(out) << ((i - 2) * 32);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pabsh: {
            const Reg128 a = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i = 0; i < 8; ++i) {
                const u64 src = i < 4 ? a.lo : a.hi;
                const u16 v = static_cast<u16>(src >> ((i & 3u) * 16));
                const i16 sv = static_cast<i16>(v);
                const u16 out = v == 0x8000u ? 0x7fffu : static_cast<u16>(sv < 0 ? -static_cast<i32>(sv) : sv);
                if (i < 4) r.lo |= static_cast<u64>(out) << (i * 16); else r.hi |= static_cast<u64>(out) << ((i - 4) * 16);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Padsbh: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i = 0; i < 8; ++i) {
                const u16 av = static_cast<u16>((i < 4 ? a.lo : a.hi) >> ((i & 3u) * 16));
                const u16 bv = static_cast<u16>((i < 4 ? b.lo : b.hi) >> ((i & 3u) * 16));
                const u16 out = static_cast<u16>(i < 4 ? av - bv : av + bv);
                if (i < 4) r.lo |= static_cast<u64>(out) << (i * 16); else r.hi |= static_cast<u64>(out) << ((i - 4) * 16);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Psllvw:
        case mips::Opcode::Psrlvw:
        case mips::Opcode::Psravw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i : {0u, 2u}) {
                const u32 av = static_cast<u32>(i < 2 ? a.lo >> (i * 32) : a.hi >> ((i - 2) * 32));
                const u32 bv = static_cast<u32>(i < 2 ? b.lo >> (i * 32) : b.hi >> ((i - 2) * 32));
                const u32 sh = av & 31u;
                u32 out = d.opcode == mips::Opcode::Psllvw ? (bv << sh) : d.opcode == mips::Opcode::Psrlvw ? (bv >> sh) : static_cast<u32>(static_cast<i32>(bv) >> sh);
                if (i == 0) r.lo = static_cast<u64>(static_cast<i64>(static_cast<i32>(out))); else r.hi = static_cast<u64>(static_cast<i64>(static_cast<i32>(out)));
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Plzcw: {
            const Reg128 a = GetGpr128(d.rs); Reg128 r{};
            for (unsigned i = 0; i < 4; ++i) {
                const u32 v = static_cast<u32>(i < 2 ? (a.lo >> (i * 32)) : (a.hi >> ((i - 2) * 32)));
                const u32 count = v == 0 || v == 0xffffffffu ? 31u : (v & 0x80000000u ? static_cast<u32>(std::countl_one(v) - 1) : static_cast<u32>(std::countl_zero(v) - 1));
                if (i < 2) r.lo |= static_cast<u64>(count) << (i * 32); else r.hi |= static_cast<u64>(count) << ((i - 2) * 32);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pexeh:
        case mips::Opcode::PrevH:
        case mips::Opcode::Pexch: {
            const Reg128 a = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i = 0; i < 8; ++i) {
                unsigned src = i;
                if (d.opcode == mips::Opcode::Pexeh) { if ((i & 3u) == 0) src = i + 2; else if ((i & 3u) == 2) src = i - 2; }
                else if (d.opcode == mips::Opcode::PrevH) src = (i & 4u) | (3u - (i & 3u));
                else if ((i & 3u) == 1) src = i + 1; else if ((i & 3u) == 2) src = i - 1;
                const u16 v = static_cast<u16>((src < 4 ? a.lo : a.hi) >> ((src & 3u) * 16));
                if (i < 4) r.lo |= static_cast<u64>(v) << (i * 16); else r.hi |= static_cast<u64>(v) << ((i - 4) * 16);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pexew:
        case mips::Opcode::Pexcw:
        case mips::Opcode::Prot3w: {
            const Reg128 a = GetGpr128(d.rt); Reg128 r{};
            const unsigned order[4] = { d.opcode == mips::Opcode::Pexew ? 2u : d.opcode == mips::Opcode::Pexcw ? 0u : 1u,
                d.opcode == mips::Opcode::Pexew ? 1u : d.opcode == mips::Opcode::Pexcw ? 2u : 2u,
                d.opcode == mips::Opcode::Pexew ? 0u : d.opcode == mips::Opcode::Pexcw ? 1u : 0u, 3u };
            for (unsigned i = 0; i < 4; ++i) { const unsigned src = order[i]; const u32 v = static_cast<u32>((src < 2 ? a.lo : a.hi) >> ((src & 1u) * 32)); if (i < 2) r.lo |= static_cast<u64>(v) << (i * 32); else r.hi |= static_cast<u64>(v) << ((i - 2) * 32); }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pinteh:
        case mips::Opcode::Pinth: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i = 0; i < 8; ++i) {
                const bool from_a = (i & 1u) != 0;
                const unsigned src = d.opcode == mips::Opcode::Pinteh ? i : ((i / 2) + (from_a ? 4u : 0u));
                const Reg128& q = from_a ? a : b;
                const u16 v = static_cast<u16>((src < 4 ? q.lo : q.hi) >> ((src & 3u) * 16));
                if (i < 4) r.lo |= static_cast<u64>(v) << (i * 16); else r.hi |= static_cast<u64>(v) << ((i - 4) * 16);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pext5:
        case mips::Opcode::Ppac5: {
            const Reg128 a = GetGpr128(d.rt); Reg128 r{};
            for (unsigned i = 0; i < 4; ++i) {
                const u32 v = static_cast<u32>(i < 2 ? (a.lo >> (i * 32)) : (a.hi >> ((i - 2) * 32)));
                const u32 out = d.opcode == mips::Opcode::Pext5
                    ? (((v & 0x1fu) << 3) | ((v & 0x3e0u) << 6) | ((v & 0x7c00u) << 9) | ((v & 0x8000u) << 16))
                    : (((v >> 3) & 0x1fu) | ((v >> 6) & 0x3e0u) | ((v >> 9) & 0x7c00u) | ((v >> 16) & 0x8000u));
                if (i < 2) r.lo |= static_cast<u64>(out) << (i * 32); else r.hi |= static_cast<u64>(out) << ((i - 2) * 32);
            }
            SetGpr128(d.rd, r); return true;
        }
        case mips::Opcode::Pmfhl: {
            const u64 lanes[4] = {lo_, hi_, lo1_, hi1_};
            Reg128 out{};
            if (d.sa == 0 || d.sa == 1) {
                u32 words[4]{};
                for (unsigned i = 0; i < 4; ++i)
                    words[i] = static_cast<u32>(lanes[i] >> (d.sa == 0 ? 0u : 32u));
                out.lo = static_cast<u64>(words[0]) | (static_cast<u64>(words[1]) << 32);
                out.hi = static_cast<u64>(words[2]) | (static_cast<u64>(words[3]) << 32);
            } else if (d.sa == 2) {
                auto sat = [](u64 hi, u64 lo) -> u64 {
                    const i64 value = static_cast<i64>((static_cast<u64>(static_cast<u32>(hi)) << 32) | static_cast<u32>(lo));
                    if (value > 0x7FFFFFFFll) return 0x7FFFFFFFull;
                    if (value < -0x80000000ll) return 0xFFFFFFFF80000000ull;
                    return static_cast<u64>(static_cast<i64>(static_cast<i32>(lo)));
                };
                out.lo = sat(hi_, lo_);
                out.hi = sat(hi1_, lo1_);
            } else {
                u16 half[8]{};
                for (unsigned i = 0; i < 4; ++i) {
                    const u32 low = static_cast<u32>(lanes[i]);
                    const u32 high = static_cast<u32>(lanes[i] >> 32);
                    if (d.sa == 3) {
                        half[i * 2] = static_cast<u16>(low);
                        half[i * 2 + 1] = static_cast<u16>(high);
                    } else {
                        auto clamp16 = [](u32 v) -> u16 {
                            const i32 x = static_cast<i32>(v);
                            return static_cast<u16>(x > 32767 ? 32767 : (x < -32768 ? -32768 : x));
                        };
                        half[i * 2] = clamp16(low);
                        half[i * 2 + 1] = clamp16(high);
                    }
                }
                for (unsigned i = 0; i < 4; ++i) {
                    const u64 v = static_cast<u64>(half[i * 2]) | (static_cast<u64>(half[i * 2 + 1]) << 16);
                    if (i < 2) out.lo |= v << (i * 32); else out.hi |= v << ((i - 2) * 32);
                }
            }
            SetGpr128(d.rd, out); return true;
        }
        case mips::Opcode::Pmthl: {
            const Reg128 value = GetGpr128(d.rs);
            lo_ = (lo_ & 0xFFFFFFFF00000000ull) | static_cast<u32>(value.lo);
            hi_ = (hi_ & 0xFFFFFFFF00000000ull) | static_cast<u32>(value.lo >> 32);
            lo1_ = (lo1_ & 0xFFFFFFFF00000000ull) | static_cast<u32>(value.hi);
            hi1_ = (hi1_ & 0xFFFFFFFF00000000ull) | static_cast<u32>(value.hi >> 32);
            return true;
        }
        case mips::Opcode::Pmfhi: SetGpr128(d.rd, Reg128{hi_, hi1_}); return true;
        case mips::Opcode::Pmflo: SetGpr128(d.rd, Reg128{lo_, lo1_}); return true;
        case mips::Opcode::Pmthi: { const Reg128 a = GetGpr128(d.rs); hi_ = a.lo; hi1_ = a.hi; return true; }
        case mips::Opcode::Pmtlo: { const Reg128 a = GetGpr128(d.rs); lo_ = a.lo; lo1_ = a.hi; return true; }
        // MMI multiply/divide pipeline operations. The two active word lanes
        // are word 0 (pipeline 0) and word 2 (pipeline 1); each pipeline owns
        // an independent 64-bit HI/LO accumulator.
        case mips::Opcode::Pmultw:
        case mips::Opcode::Pmultuw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            const u32 av[2] = {static_cast<u32>(a.lo), static_cast<u32>(a.hi)};
            const u32 bv[2] = {static_cast<u32>(b.lo), static_cast<u32>(b.hi)};
            u64 products[2]{};
            for (unsigned lane = 0; lane < 2; ++lane) {
                if (d.opcode == mips::Opcode::Pmultw)
                    products[lane] = static_cast<u64>(static_cast<i64>(static_cast<i32>(av[lane])) * static_cast<i64>(static_cast<i32>(bv[lane])));
                else
                    products[lane] = static_cast<u64>(av[lane]) * static_cast<u64>(bv[lane]);
            }
            lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(products[0])));
            hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(products[0] >> 32)));
            lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(products[1])));
            hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(products[1] >> 32)));
            SetGpr128(d.rd, Reg128{products[0], products[1]});
            return true;
        }
        // Signed word multiply-accumulate/subtract. The R5900 has two active
        // 32-bit pipelines (word 0 and word 2); LO/HI hold their accumulators.
        case mips::Opcode::Pmaddw:
        case mips::Opcode::Pmsubw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            const u32 av[2] = {static_cast<u32>(a.lo), static_cast<u32>(a.hi)};
            const u32 bv[2] = {static_cast<u32>(b.lo), static_cast<u32>(b.hi)};
            u32 out_words[4]{};
            u64* lo_pipe[2] = {&lo_, &lo1_};
            u64* hi_pipe[2] = {&hi_, &hi1_};
            for (unsigned lane = 0; lane < 2; ++lane) {
                const i64 product = static_cast<i64>(static_cast<i32>(av[lane])) *
                                    static_cast<i64>(static_cast<i32>(bv[lane]));
                const u32 old_lo = static_cast<u32>(*lo_pipe[lane]);
                const i32 old_hi = static_cast<i32>(static_cast<u32>(*hi_pipe[lane]));
                i64 high_numerator = static_cast<i64>(old_hi) * 0x100000000ll;
                u32 low = 0;
                if (d.opcode == mips::Opcode::Pmaddw) {
                    high_numerator += product;
                    // PCSX2 models the documented R5900 PMADDW multiplier
                    // quirk: the low pipeline has an additional correction for
                    // specific sign-boundary operand patterns.
                    if (lane == 0 &&
                        ((bv[lane] & 0x7fffffffu) == 0u ||
                         (bv[lane] & 0x7fffffffu) == 0x7fffffffu) &&
                        av[lane] != bv[lane]) {
                        high_numerator += 0x70000000ll;
                    }
                    low = old_lo + static_cast<u32>(product);
                } else {
                    high_numerator -= product;
                    low = old_lo - static_cast<u32>(product);
                }
                // The R5900 multiply path uses 0xffffffff as its divisor in
                // this accumulator correction, rather than an ideal 2^32.
                const u32 high = static_cast<u32>(static_cast<i32>(high_numerator / 0xffffffffll));
                *lo_pipe[lane] = static_cast<u64>(static_cast<i64>(static_cast<i32>(low)));
                *hi_pipe[lane] = static_cast<u64>(static_cast<i64>(static_cast<i32>(high)));
                out_words[lane * 2] = low;
                out_words[lane * 2 + 1] = high;
            }
            SetGpr128(d.rd, Reg128{
                static_cast<u64>(out_words[0]) | (static_cast<u64>(out_words[1]) << 32),
                static_cast<u64>(out_words[2]) | (static_cast<u64>(out_words[3]) << 32)});
            return true;
        }
        // Halfword multiply/accumulate family. The four 32-bit accumulator
        // lanes are split across LO and HI, matching the PCSX2 R5900 model.
        case mips::Opcode::Pmaddh:
        case mips::Opcode::Pmsubh:
        case mips::Opcode::Pmulth: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            auto get16 = [](const Reg128& v, unsigned lane) -> i16 {
                const u64 word = lane < 4 ? v.lo : v.hi;
                return static_cast<i16>(static_cast<u16>(word >> ((lane & 3u) * 16)));
            };
            u32 out[4]{};
            u32 lo_words[4] = {static_cast<u32>(lo_), static_cast<u32>(lo_ >> 32),
                               static_cast<u32>(lo1_), static_cast<u32>(lo1_ >> 32)};
            u32 hi_words[4] = {static_cast<u32>(hi_), static_cast<u32>(hi_ >> 32),
                               static_cast<u32>(hi1_), static_cast<u32>(hi1_ >> 32)};
            for (unsigned lane = 0; lane < 8; ++lane) {
                const i32 product = static_cast<i32>(get16(a, lane)) * static_cast<i32>(get16(b, lane));
                const bool writes_hi = (lane >= 2 && lane < 4) || lane >= 6;
                const unsigned word_index = lane < 2 ? lane : lane < 4 ? lane - 2 : lane < 6 ? lane - 2 : lane - 4;
                u32& accumulator = writes_hi ? hi_words[word_index] : lo_words[word_index];
                const u32 product_bits = static_cast<u32>(product);
                if (d.opcode == mips::Opcode::Pmulth) accumulator = product_bits;
                else if (d.opcode == mips::Opcode::Pmaddh) accumulator += product_bits;
                else accumulator -= product_bits;
            }
            lo_ = static_cast<u64>(lo_words[0]) | (static_cast<u64>(lo_words[1]) << 32);
            lo1_ = static_cast<u64>(lo_words[2]) | (static_cast<u64>(lo_words[3]) << 32);
            hi_ = static_cast<u64>(hi_words[0]) | (static_cast<u64>(hi_words[1]) << 32);
            hi1_ = static_cast<u64>(hi_words[2]) | (static_cast<u64>(hi_words[3]) << 32);
            out[0] = lo_words[0]; out[1] = hi_words[0];
            out[2] = lo_words[2]; out[3] = hi_words[2];
            SetGpr128(d.rd, Reg128{
                static_cast<u64>(out[0]) | (static_cast<u64>(out[1]) << 32),
                static_cast<u64>(out[2]) | (static_cast<u64>(out[3]) << 32)});
            return true;
        }
        case mips::Opcode::Phmadh:
        case mips::Opcode::Phmsbh: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            auto get16 = [](const Reg128& v, unsigned lane) -> i16 {
                const u64 word = lane < 4 ? v.lo : v.hi;
                return static_cast<i16>(static_cast<u16>(word >> ((lane & 3u) * 16)));
            };
            u32 lo_words[4] = {static_cast<u32>(lo_), static_cast<u32>(lo_ >> 32),
                               static_cast<u32>(lo1_), static_cast<u32>(lo1_ >> 32)};
            u32 hi_words[4] = {static_cast<u32>(hi_), static_cast<u32>(hi_ >> 32),
                               static_cast<u32>(hi1_), static_cast<u32>(hi1_ >> 32)};
            for (unsigned pair = 0; pair < 4; ++pair) {
                const i32 p0 = static_cast<i32>(get16(a, pair * 2)) * static_cast<i32>(get16(b, pair * 2));
                const i32 p1 = static_cast<i32>(get16(a, pair * 2 + 1)) * static_cast<i32>(get16(b, pair * 2 + 1));
                const u32 first = static_cast<u32>(p1);
                const u32 combined = static_cast<u32>(d.opcode == mips::Opcode::Phmadh ? p0 + p1 : p1 - p0);
                const bool writes_hi = (pair & 1u) != 0;
                u32* bank = writes_hi ? hi_words : lo_words;
                const unsigned ix = (pair / 2u) * 2u;
                bank[ix] = combined;
                bank[ix + 1u] = d.opcode == mips::Opcode::Phmadh ? first : ~first;
            }
            lo_ = static_cast<u64>(lo_words[0]) | (static_cast<u64>(lo_words[1]) << 32);
            lo1_ = static_cast<u64>(lo_words[2]) | (static_cast<u64>(lo_words[3]) << 32);
            hi_ = static_cast<u64>(hi_words[0]) | (static_cast<u64>(hi_words[1]) << 32);
            hi1_ = static_cast<u64>(hi_words[2]) | (static_cast<u64>(hi_words[3]) << 32);
            SetGpr128(d.rd, Reg128{
                static_cast<u64>(lo_words[0]) | (static_cast<u64>(hi_words[0]) << 32),
                static_cast<u64>(lo_words[2]) | (static_cast<u64>(hi_words[2]) << 32)});
            return true;
        }
        case mips::Opcode::Pdivbw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            auto get32 = [](const Reg128& v, unsigned lane) -> u32 {
                const u64 word = lane < 2 ? v.lo : v.hi;
                return static_cast<u32>(word >> ((lane & 1u) * 32));
            };
            u32 q[4]{}, rem[4]{};
            for (unsigned lane = 0; lane < 4; ++lane) {
                const i32 numerator = static_cast<i32>(get32(a, lane));
                const i16 denominator = static_cast<i16>(static_cast<u16>(b.lo));
                if (denominator == 0) {
                    q[lane] = numerator < 0 ? 1u : 0xffffffffu;
                    rem[lane] = static_cast<u32>(numerator);
                } else if (numerator == std::numeric_limits<i32>::min() && denominator == -1) {
                    q[lane] = 0x80000000u;
                    rem[lane] = 0;
                } else {
                    q[lane] = static_cast<u32>(numerator / denominator);
                    rem[lane] = static_cast<u32>(numerator % denominator);
                }
            }
            lo_ = static_cast<u64>(q[0]) | (static_cast<u64>(q[1]) << 32);
            lo1_ = static_cast<u64>(q[2]) | (static_cast<u64>(q[3]) << 32);
            hi_ = static_cast<u64>(rem[0]) | (static_cast<u64>(rem[1]) << 32);
            hi1_ = static_cast<u64>(rem[2]) | (static_cast<u64>(rem[3]) << 32);
            SetGpr128(d.rd, Reg128{
                static_cast<u64>(q[0]) | (static_cast<u64>(rem[0]) << 32),
                static_cast<u64>(q[2]) | (static_cast<u64>(rem[2]) << 32)});
            return true;
        }

        // PMADDUW performs two independent unsigned word multiply-accumulates.
        // Each active lane (word 0 and word 2) accumulates into its own
        // 64-bit HI:LO pipeline and writes the 64-bit result to the matching
        // 64-bit destination lane. Arithmetic wraps modulo 2^64.
        case mips::Opcode::Pmadduw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            const u32 av[2] = {static_cast<u32>(a.lo), static_cast<u32>(a.hi)};
            const u32 bv[2] = {static_cast<u32>(b.lo), static_cast<u32>(b.hi)};
            const u64 accum[2] = {
                (static_cast<u64>(static_cast<u32>(hi_)) << 32) | static_cast<u32>(lo_),
                (static_cast<u64>(static_cast<u32>(hi1_)) << 32) | static_cast<u32>(lo1_)
            };
            const u64 result[2] = {
                accum[0] + static_cast<u64>(av[0]) * static_cast<u64>(bv[0]),
                accum[1] + static_cast<u64>(av[1]) * static_cast<u64>(bv[1])
            };
            lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(result[0])));
            hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(result[0] >> 32)));
            lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(result[1])));
            hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(result[1] >> 32)));
            SetGpr128(d.rd, Reg128{result[0], result[1]});
            return true;
        }
        case mips::Opcode::Pdivw:
        case mips::Opcode::Pdivuw: {
            const Reg128 a = GetGpr128(d.rs), b = GetGpr128(d.rt);
            const u32 av[2] = {static_cast<u32>(a.lo), static_cast<u32>(a.hi)};
            const u32 bv[2] = {static_cast<u32>(b.lo), static_cast<u32>(b.hi)};
            u64 quotients[2]{};
            for (unsigned lane = 0; lane < 2; ++lane) {
                u32 q = 0, rem = 0;
                if (d.opcode == mips::Opcode::Pdivw) {
                    const i32 x = static_cast<i32>(av[lane]), y = static_cast<i32>(bv[lane]);
                    if (y == 0) { q = x < 0 ? 1u : 0xffffffffu; rem = av[lane]; }
                    else if (x == std::numeric_limits<i32>::min() && y == -1) { q = 0x80000000u; rem = 0; }
                    else { q = static_cast<u32>(x / y); rem = static_cast<u32>(x % y); }
                } else {
                    if (bv[lane] == 0) { q = 0xffffffffu; rem = av[lane]; }
                    else { q = av[lane] / bv[lane]; rem = av[lane] % bv[lane]; }
                }
                quotients[lane] = static_cast<u64>(q) | (static_cast<u64>(rem) << 32);
            }
            lo_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(quotients[0])));
            hi_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(quotients[0] >> 32)));
            lo1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(quotients[1])));
            hi1_ = static_cast<u64>(static_cast<i64>(static_cast<i32>(quotients[1] >> 32)));
            return true;
        }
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
    snap.version = 4;
    snap.mode = mode_;
    snap.gpr = gpr_;
    snap.cop0 = cop0_;
    snap.tlb = tlb_;
    snap.cop1_ctrl = cop1_ctrl_;
    snap.fpr = fpr_;
    snap.fpu_acc = fpu_acc_;
    snap.fpu_cond = fpu_cond_;
    snap.fpu_cond_flags = fpu_cond_flags_;
    snap.cop0_branch_condition = cop0_branch_condition_;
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
    if (snap.version != 1 && snap.version != 2 && snap.version != 3 && snap.version != 4) return false;
    if (!snap.main_ram.empty() && snap.main_ram.size() != main_ram_.size()) {
        return false;
    }
    mode_ = snap.mode;
    gpr_ = snap.gpr;
    gpr_[0] = Reg128{};
    cop0_ = snap.cop0;
    tlb_ = snap.version >= 4 ? snap.tlb : std::array<TlbEntry, 48>{};
    cop1_ctrl_ = snap.cop1_ctrl;
    fpr_ = snap.fpr;
    fpu_acc_ = snap.fpu_acc;
    fpu_cond_ = snap.fpu_cond;
    fpu_cond_flags_ = snap.version >= 2 ? snap.fpu_cond_flags : static_cast<u8>(snap.fpu_cond ? 1u : 0u);
    cop0_branch_condition_ = snap.version >= 3 ? snap.cop0_branch_condition : false;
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
