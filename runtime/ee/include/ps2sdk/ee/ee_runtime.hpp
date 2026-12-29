#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace ps2sdk::ee {

struct alignas(16) Reg128 {
    u64 lo = 0;
    u64 hi = 0;
};

constexpr std::size_t kMainRamSize = 32u * 1024u * 1024u;  // 32 MB
constexpr std::size_t kScratchpadSize = 16u * 1024u;       // 16 KB
constexpr GuestAddress kScratchpadBase = 0x70000000u;

class EeRuntime {
public:
    using FunctionHandler = std::function<void(EeRuntime&)>;
    using SyscallHandler = std::function<void(EeRuntime&, GuestAddress pc, u32 syscall_id)>;
    using UnsupportedHandler = std::function<void(EeRuntime&, GuestAddress pc, u32 raw)>;

    explicit EeRuntime(std::size_t main_ram_bytes = kMainRamSize);

    void Reset();

    // GPRs (128-bit storage, $zero always returns 0)
    [[nodiscard]] u32 GetGprU32(u8 reg) const noexcept;
    [[nodiscard]] i32 GetGprI32(u8 reg) const noexcept;
    [[nodiscard]] u64 GetGprU64(u8 reg) const noexcept;
    [[nodiscard]] i64 GetGprI64(u8 reg) const noexcept;
    [[nodiscard]] Reg128 GetGpr128(u8 reg) const noexcept;
    void SetGprU32(u8 reg, u32 value) noexcept;
    void SetGprU64(u8 reg, u64 value) noexcept;
    void SetGpr128(u8 reg, Reg128 value) noexcept;

    // HI/LO registers
    [[nodiscard]] u64 GetHi() const noexcept { return hi_; }
    [[nodiscard]] u64 GetLo() const noexcept { return lo_; }
    void SetHi(u64 v) noexcept { hi_ = v; }
    void SetLo(u64 v) noexcept { lo_ = v; }

    // COP0 interrupt enable state (EI / DI)
    [[nodiscard]] bool InterruptsEnabled() const noexcept { return interrupts_enabled_; }
    void SetInterruptsEnabled(bool enabled) noexcept { interrupts_enabled_ = enabled; }

    // COP1 single-precision FPU registers & control registers (e.g. FCSR=$31)
    [[nodiscard]] float GetFpr(u8 reg) const noexcept;
    void SetFpr(u8 reg, float value) noexcept;
    [[nodiscard]] u32 GetCop1Ctrl(u8 reg) const noexcept;
    void SetCop1Ctrl(u8 reg, u32 value) noexcept;

    // R5900 MMI 128-bit integer ops
    void ExecMmiPaddw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPadduw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPsubw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPand(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPor(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPxor(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPnor(u8 rd, u8 rs, u8 rt) noexcept;

    // Memory access (Main RAM & Scratchpad)
    [[nodiscard]] u8 Read8(GuestAddress addr) const;
    [[nodiscard]] u16 Read16(GuestAddress addr) const;
    [[nodiscard]] u32 Read32(GuestAddress addr) const;
    [[nodiscard]] u64 Read64(GuestAddress addr) const;
    [[nodiscard]] Reg128 Read128(GuestAddress addr) const;
    void Write8(GuestAddress addr, u8 value);
    void Write16(GuestAddress addr, u16 value);
    void Write32(GuestAddress addr, u32 value);
    void Write64(GuestAddress addr, u64 value);
    void Write128(GuestAddress addr, Reg128 value);

    // Function dispatch & hooks
    void RegisterFunction(GuestAddress vaddr, FunctionHandler fn);
    void DispatchCall(GuestAddress vaddr);
    void SetSyscallHandler(SyscallHandler handler);
    void SetUnsupportedHandler(UnsupportedHandler handler);
    void HandleSyscall(GuestAddress pc);
    void HandleUnsupported(GuestAddress pc, u32 raw);

    // Diagnostics / interpreter state
    [[nodiscard]] u64 UnsupportedTrapCount() const noexcept { return unsupported_traps_; }
    [[nodiscard]] u64 SyscallCount() const noexcept { return syscalls_; }

    // Execute a single decoded MIPS R5900 instruction (reference interpreter fallback)
    bool StepInterpreter(GuestAddress pc, u32 raw);

private:
    u8* MapAddress(GuestAddress addr, std::size_t access_size);
    const u8* MapAddress(GuestAddress addr, std::size_t access_size) const;

    std::array<Reg128, 32> gpr_{};
    std::array<u32, 32> cop0_{};
    std::array<u32, 32> cop1_ctrl_{};
    std::array<float, 32> fpr_{};
    bool interrupts_enabled_ = false;
    u64 hi_ = 0, lo_ = 0;
    u32 pc_ = 0;

    std::vector<u8> main_ram_;
    std::array<u8, kScratchpadSize> scratchpad_{};

    std::unordered_map<GuestAddress, FunctionHandler> dispatch_table_;
    SyscallHandler syscall_handler_;
    UnsupportedHandler unsupported_handler_;
    u64 unsupported_traps_ = 0;
    u64 syscalls_ = 0;
};

}  // namespace ps2sdk::ee
