#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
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

// COP0 register indices
constexpr u8 kCop0Status = 12;
constexpr u8 kCop0Cause = 13;
constexpr u8 kCop0Epc = 14;
constexpr u8 kCop0ErrorEpc = 30;

enum class ExecutionMode {
    NativeRecompiled,
    InterpreterFallback,
    Mixed,
};

enum class ExceptionCode : u32 {
    None = 0,
    Interrupt = 0x100,
    AddressErrorLoad = 4,
    AddressErrorStore = 5,
    Syscall = 8,
    Breakpoint = 9,
    ReservedInstruction = 10,
    ArithmeticOverflow = 12,
    Trap = 13,
    UnsupportedInstruction = 0x200,
};

struct EeStats {
    u64 total_instructions = 0;
    u64 native_instructions = 0;
    u64 interpreter_instructions = 0;
    u64 unsupported_instructions = 0;
    u64 syscall_count = 0;
    u64 branch_count = 0;
    u64 exception_count = 0;
    u64 fallback_transitions = 0;
};

struct TraceEntry {
    GuestAddress pc = 0;
    u32 raw = 0;
    bool interpreted = false;
};

struct TlbEntry {
    u32 page_mask = 0;
    u32 entry_hi = 0;
    u32 entry_lo0 = 0;
    u32 entry_lo1 = 0;
};

struct EeSnapshot {
    u32 version = 1;
    ExecutionMode mode = ExecutionMode::Mixed;
    std::array<Reg128, 32> gpr{};
    std::array<u32, 32> cop0{};
    std::array<TlbEntry, 48> tlb{};
    std::array<u32, 32> cop1_ctrl{};
    std::array<float, 32> fpr{};
    float fpu_acc = 0.0f;
    bool fpu_cond = false;
    u8 fpu_cond_flags = 0;
    bool cop0_branch_condition = false;
    bool interrupts_enabled = false;
    u64 hi = 0, lo = 0;
    u64 hi1 = 0, lo1 = 0;
    u32 sa = 0;
    GuestAddress pc = 0;
    bool branch_pending = false;
    bool in_delay_slot = false;
    bool nullify_delay_slot = false;
    GuestAddress branch_target = 0;
    std::array<u8, kScratchpadSize> scratchpad{};
    std::vector<u8> main_ram;
};

class EeRuntime {
public:
    using FunctionHandler = std::function<void(EeRuntime&)>;
    using SyscallHandler = std::function<void(EeRuntime&, GuestAddress pc, u32 syscall_id)>;
    using UnsupportedHandler = std::function<void(EeRuntime&, GuestAddress pc, u32 raw)>;
    using ExceptionHandler = std::function<void(EeRuntime&, ExceptionCode code, GuestAddress pc)>;

    explicit EeRuntime(std::size_t main_ram_bytes = kMainRamSize);

    void Reset();

    // Runtime state serialization (GPR/COP0/COP1/HI/LO/PC/branch/scratchpad/optional RAM)
    [[nodiscard]] EeSnapshot SaveState(bool include_ram = true) const;
    bool LoadState(const EeSnapshot& snap);

    // Execution mode control
    void SetExecutionMode(ExecutionMode mode) noexcept { mode_ = mode; }
    [[nodiscard]] ExecutionMode GetExecutionMode() const noexcept { return mode_; }

    // Program counter & branch state
    [[nodiscard]] GuestAddress GetPc() const noexcept { return pc_; }
    void SetPc(GuestAddress pc) noexcept { pc_ = pc; }
    [[nodiscard]] bool IsBranchPending() const noexcept { return branch_pending_; }
    [[nodiscard]] GuestAddress GetBranchTarget() const noexcept { return branch_target_; }
    [[nodiscard]] bool IsInDelaySlot() const noexcept { return in_delay_slot_; }
    [[nodiscard]] bool IsDelaySlotNullified() const noexcept { return nullify_delay_slot_; }
    void ClearNullifiedDelaySlot() noexcept { nullify_delay_slot_ = false; }
    void ClearBranchState() noexcept {
        branch_pending_ = false;
        branch_target_ = 0;
        in_delay_slot_ = false;
        nullify_delay_slot_ = false;
    }

    // GPRs (128-bit storage, $zero always returns 0)
    [[nodiscard]] u32 GetGprU32(u8 reg) const noexcept;
    [[nodiscard]] i32 GetGprI32(u8 reg) const noexcept;
    [[nodiscard]] u64 GetGprU64(u8 reg) const noexcept;
    [[nodiscard]] i64 GetGprI64(u8 reg) const noexcept;
    [[nodiscard]] Reg128 GetGpr128(u8 reg) const noexcept;
    void SetGprU32(u8 reg, u32 value) noexcept;
    void SetGprU64(u8 reg, u64 value) noexcept;
    void SetGpr128(u8 reg, Reg128 value) noexcept;

    // HI/LO registers (Pipeline 0 & R5900 Pipeline 1)
    [[nodiscard]] u64 GetHi() const noexcept { return hi_; }
    [[nodiscard]] u64 GetLo() const noexcept { return lo_; }
    void SetHi(u64 v) noexcept { hi_ = v; }
    void SetLo(u64 v) noexcept { lo_ = v; }
    [[nodiscard]] u64 GetHi1() const noexcept { return hi1_; }
    [[nodiscard]] u64 GetLo1() const noexcept { return lo1_; }
    void SetHi1(u64 v) noexcept { hi1_ = v; }
    void SetLo1(u64 v) noexcept { lo1_ = v; }
    [[nodiscard]] u32 GetSa() const noexcept { return sa_; }
    // R5900 SA is a 7-bit control register; writes discard upper GPR bits.
    void SetSa(u32 v) noexcept { sa_ = v & 0x7Fu; }
    void ExecMtsa(u8 rs) noexcept { SetSa(GetGprU32(rs)); }

    // Multiply/Divide helpers (shared by generated code and interpreter)
    void ExecMadd(u8 rs, u8 rt, u8 rd, bool is_unsigned) noexcept;
    void ExecMfc2(u8 rt, u8 fs, u8 lane) noexcept;
    void ExecMtc2(u8 rt, u8 fs, u8 lane) noexcept;
    void ExecMult(u8 rs, u8 rt) noexcept;
    void ExecMultu(u8 rs, u8 rt) noexcept;
    void ExecDiv(u8 rs, u8 rt) noexcept;
    void ExecDivu(u8 rs, u8 rt) noexcept;
    void ExecDmult(u8 rs, u8 rt) noexcept;
    void ExecDmultu(u8 rs, u8 rt) noexcept;
    void ExecDdiv(u8 rs, u8 rt) noexcept;
    void ExecDdivu(u8 rs, u8 rt) noexcept;
    void ExecMult1(u8 rs, u8 rt) noexcept;
    void ExecMultu1(u8 rs, u8 rt) noexcept;
    void ExecDiv1(u8 rs, u8 rt) noexcept;
    void ExecDivu1(u8 rs, u8 rt) noexcept;

    // COP0 registers & interrupt enable state (EI / DI)
    [[nodiscard]] u32 GetCop0(u8 reg) const noexcept;
    // External EE/DMA integration updates the COP0 branch-condition signal.
    [[nodiscard]] bool GetCop0BranchCondition() const noexcept { return cop0_branch_condition_; }
    void SetCop0BranchCondition(bool value) noexcept { cop0_branch_condition_ = value; }
    void SetCop0(u8 reg, u32 value) noexcept;
    [[nodiscard]] bool InterruptsEnabled() const noexcept { return interrupts_enabled_; }
    // True when an enabled external/internal Cause.IP line is eligible for EE
    // interrupt acceptance.
    [[nodiscard]] bool HasAcceptableInterrupt() const noexcept;
    // Accept one pending interrupt at an instruction boundary and enter the
    // general exception vector. Returns false when no interrupt is eligible.
    // BEV selects the bootstrap vector; callers may override either vector.
    bool TryAcceptInterrupt(GuestAddress normal_vector = 0x80000180u,
                            GuestAddress bootstrap_vector = 0xBFC00380u);
    void SetInterruptsEnabled(bool enabled) noexcept;
    // Execute R5900 ERET semantics (ERL/ErrorEPC takes precedence over EXL/EPC).
    void ExecTlbr() noexcept;
    void ExecTlbwi() noexcept;
    void ExecTlbwr() noexcept;
    void ExecTlbp() noexcept;
    void ExecEret() noexcept;

    // COP1 single-precision FPU registers, accumulator, condition bit, & control regs
    [[nodiscard]] float GetFpr(u8 reg) const noexcept;
    void SetFpr(u8 reg, float value) noexcept;
    [[nodiscard]] float GetFpuAcc() const noexcept { return fpu_acc_; }
    void SetFpuAcc(float value) noexcept { fpu_acc_ = value; }
    [[nodiscard]] bool GetFpuCond(u8 cc = 0) const noexcept { return cc < 8 ? ((fpu_cond_flags_ >> cc) & 1u) != 0 : false; }
    void SetFpuCond(bool cond, u8 cc = 0) noexcept;
    [[nodiscard]] u32 GetCop1Ctrl(u8 reg) const noexcept;
    void SetCop1Ctrl(u8 reg, u32 value) noexcept;
    void ExecMtc1(u8 rt, u8 fs) noexcept;
    void ExecMfc1(u8 rt, u8 fs) noexcept;


    // COP2 / VU0 register transfer bridge (VF00 hardwired to {0,0,0,1.0f}, VI00 hardwired to 0)
    [[nodiscard]] Reg128 GetCop2Vf(u8 reg) const noexcept;
    void SetCop2Vf(u8 reg, Reg128 val) noexcept;
    [[nodiscard]] u32 GetCop2Ctrl(u8 reg) const noexcept;
    void SetCop2Ctrl(u8 reg, u32 val) noexcept;
    void ExecLdl(u8 rt, GuestAddress addr) noexcept;
    void ExecLdr(u8 rt, GuestAddress addr) noexcept;
    void ExecSdl(u8 rt, GuestAddress addr) noexcept;
    void ExecSdr(u8 rt, GuestAddress addr) noexcept;
    void ExecMtsab(u8 rs, i16 imm) noexcept;
    void ExecMtsah(u8 rs, i16 imm) noexcept;
    void ExecQmfc2(u8 rt, u8 fs) noexcept;
    void ExecQmtc2(u8 rt, u8 fs) noexcept;
    void ExecCfc2(u8 rt, u8 fs) noexcept;
    void ExecCtc2(u8 rt, u8 fs) noexcept;
    void ExecLqc2(u8 ft, GuestAddress addr) noexcept;
    void ExecSqc2(u8 ft, GuestAddress addr) noexcept;
    void ExecVu0MacroVec(u8 fd, u8 fs, u8 ft, u8 dest, u8 op) noexcept;
    void ExecVu0MacroBc(u8 fd, u8 fs, u8 ft, u8 dest, u8 op, u8 bc) noexcept;
    void ExecVu0MacroAccBc(u8 fs, u8 ft, u8 dest, u8 op, u8 bc) noexcept;
    [[nodiscard]] float GetVu0Acc(u8 lane) const noexcept { return vu0_acc_[lane & 3u]; }
    void ExecVu0MacroMaddBc(u8 fd, u8 fs, u8 ft, u8 dest, u8 bc) noexcept;
    void ExecVu0MacroQOp(u8 fd, u8 fs, u8 dest, u8 op) noexcept;
    void ExecVu0MacroOpMula(u8 fs, u8 ft, u8 dest) noexcept;
    void ExecVu0MacroOpMum(u8 fd, u8 fs, u8 ft, u8 dest) noexcept;
    void ExecVu0MacroUnary(u8 ft, u8 fs, u8 dest, u8 op) noexcept;
    void ExecVu0MacroQ(u8 fs, u8 ft, u8 fsf, u8 ftf, u8 op) noexcept;
    [[nodiscard]] float GetVu0Q() const noexcept { return vu0_q_; }
    using MmioWriteFn = std::function<bool(GuestAddress addr, u64 value, u32 width_bytes)>;
    using MmioReadFn = std::function<bool(GuestAddress addr, u64& value, u32 width_bytes)>;
    void SetMmioWriteCallback(MmioWriteFn fn) { mmio_write_cb_ = std::move(fn); }
    void SetMmioReadCallback(MmioReadFn fn) { mmio_read_cb_ = std::move(fn); }

    // R5900 MMI 128-bit integer ops
    void ExecMmiPaddb(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPaddh(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPaddw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPadduw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPsubb(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPsubh(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPsubw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPsubuw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPmaxw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPminw(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPand(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPor(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPxor(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPnor(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPcpyld(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPcpyud(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiPcpyh(u8 rd, u8 rt) noexcept;
    void ExecMmiExt(u8 rd, u8 rs, u8 rt, u8 subop) noexcept;
    void ExecMmiPac(u8 rd, u8 rs, u8 rt, u8 subop) noexcept;
    void ExecMmiCmp(u8 rd, u8 rs, u8 rt, u8 subop) noexcept;
    void ExecMmiSat(u8 rd, u8 rs, u8 rt, u8 subop) noexcept;
    void ExecMmiUsat(u8 rd, u8 rs, u8 rt, u8 subop) noexcept;
    void ExecMmiQfsrv(u8 rd, u8 rs, u8 rt) noexcept;
    void ExecMmiShift(u8 rd, u8 rt, u8 sa, u8 subop) noexcept;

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
    bool LoadBuffer(GuestAddress vaddr, const u8* src, std::size_t size);
    bool ClearBuffer(GuestAddress vaddr, std::size_t size);
    [[nodiscard]] std::size_t MainRamSize() const noexcept { return main_ram_.size(); }

    // Function dispatch & hooks
    void RegisterFunction(GuestAddress vaddr, FunctionHandler fn);
    [[nodiscard]] bool HasFunction(GuestAddress vaddr) const;
    [[nodiscard]] std::size_t RegisteredFunctionCount() const noexcept { return dispatch_table_.size(); }
    void DispatchCall(GuestAddress vaddr);
    void SetSyscallHandler(SyscallHandler handler);
    void SetUnsupportedHandler(UnsupportedHandler handler);
    void SetExceptionHandler(ExceptionHandler handler);
    void HandleSyscall(GuestAddress pc);
    void HandleBreak(GuestAddress pc);
    void HandleUnsupported(GuestAddress pc, u32 raw);
    void RaiseException(ExceptionCode code, GuestAddress pc);

    // Tracing & diagnostics
    void SetTraceEnabled(bool enabled, std::size_t max_entries = 1024);
    [[nodiscard]] const std::deque<TraceEntry>& GetTrace() const noexcept { return trace_; }
    void ClearTrace() noexcept { trace_.clear(); }
    void RecordNativeInstruction() noexcept {
        ++stats_.native_instructions;
        ++stats_.total_instructions;
    }
    [[nodiscard]] const EeStats& Stats() const noexcept { return stats_; }
    [[nodiscard]] u64 UnsupportedTrapCount() const noexcept { return stats_.unsupported_instructions; }
    [[nodiscard]] u64 SyscallCount() const noexcept { return stats_.syscall_count; }
    [[nodiscard]] std::string LastUnsupportedDiagnostic() const { return last_unsupported_diag_; }

    // Execute a single decoded MIPS R5900 instruction (reference interpreter fallback)
    bool StepInterpreter(GuestAddress pc, u32 raw);

    // Execute a program in EE memory using the reference interpreter with delay slot support.
    // Stops when returning to sentinel_ra, hitting an unsupported instruction, or reaching max_steps.
    std::size_t RunInterpreter(
        GuestAddress start_pc,
        std::size_t max_steps = 100000,
        GuestAddress sentinel_ra = 0xFFFFFFFCu);

private:
    u8* MapAddress(GuestAddress addr, std::size_t access_size);
    const u8* MapAddress(GuestAddress addr, std::size_t access_size) const;
    void RecordTrace(GuestAddress pc, u32 raw, bool interpreted);

    ExecutionMode mode_ = ExecutionMode::Mixed;
    std::array<Reg128, 32> gpr_{};
    std::array<u32, 32> cop0_{};
    std::array<TlbEntry, 48> tlb_{};
    std::array<u32, 32> cop1_ctrl_{};
    std::array<Reg128, 32> cop2_vf_{};
    std::array<float, 4> vu0_acc_{};
    float vu0_q_ = 1.0f;
    MmioWriteFn mmio_write_cb_{};
    MmioReadFn mmio_read_cb_{};
    std::array<u32, 32> cop2_ctrl_{};
    std::array<float, 32> fpr_{};
    float fpu_acc_ = 0.0f;
    bool fpu_cond_ = false;
    u8 fpu_cond_flags_ = 0;
    bool cop0_branch_condition_ = false;
    bool interrupts_enabled_ = false;
    u64 hi_ = 0, lo_ = 0;
    u64 hi1_ = 0, lo1_ = 0;
    u32 sa_ = 0;
    GuestAddress pc_ = 0;

    // Delay slot state
    bool branch_pending_ = false;
    bool in_delay_slot_ = false;
    bool nullify_delay_slot_ = false;
    GuestAddress branch_target_ = 0;

    std::vector<u8> main_ram_;
    std::array<u8, kScratchpadSize> scratchpad_{};

    std::unordered_map<GuestAddress, FunctionHandler> dispatch_table_;
    SyscallHandler syscall_handler_;
    UnsupportedHandler unsupported_handler_;
    ExceptionHandler exception_handler_;

    EeStats stats_{};
    bool trace_enabled_ = false;
    std::size_t trace_limit_ = 1024;
    std::deque<TraceEntry> trace_;
    std::string last_unsupported_diag_;
};

}  // namespace ps2sdk::ee
