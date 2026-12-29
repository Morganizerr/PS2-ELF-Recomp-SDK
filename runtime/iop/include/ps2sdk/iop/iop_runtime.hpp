#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace ps2sdk::iop {

constexpr std::size_t kIopRamSize = 2u * 1024u * 1024u;  // 2 MB IOP RAM

struct IopModuleInfo {
    std::string name;
    u32 load_addr = 0;
    u32 size = 0;
    bool active = false;
};

struct IopTimers {
    u32 counter0 = 0;
    u32 counter1 = 0;
    u32 counter2 = 0;
    void Tick(u32 cycles) noexcept {
        counter0 += cycles;
        counter1 += cycles;
        counter2 += cycles;
    }
};

class IopRuntime {
public:
    IopRuntime() : ram_(kIopRamSize, 0) {}

    void Reset() {
        gpr_.fill(0);
        hi_ = 0;
        lo_ = 0;
        pc_ = 0;
        irq_stat_ = 0;
        irq_mask_ = 0;
        timers_ = IopTimers{};
        steps_executed_ = 0;
        std::fill(ram_.begin(), ram_.end(), u8{0});
        modules_.clear();
    }

    // GPR / HI / LO / PC accessors
    [[nodiscard]] u32 GetGpr(u8 reg) const noexcept { return (reg == 0 || reg >= 32) ? 0u : gpr_[reg]; }
    void SetGpr(u8 reg, u32 val) noexcept { if (reg > 0 && reg < 32) gpr_[reg] = val; }
    [[nodiscard]] u32 GetHi() const noexcept { return hi_; }
    [[nodiscard]] u32 GetLo() const noexcept { return lo_; }
    [[nodiscard]] u32 GetPc() const noexcept { return pc_; }
    void SetPc(u32 pc) noexcept { pc_ = pc; }

    // Interrupt controller state
    void RaiseIrq(u32 mask) noexcept { irq_stat_ |= mask; }
    void AckIrq(u32 mask) noexcept { irq_stat_ &= ~mask; }
    void SetIrqMask(u32 mask) noexcept { irq_mask_ = mask; }
    [[nodiscard]] u32 IrqStat() const noexcept { return irq_stat_; }
    [[nodiscard]] u32 IrqMask() const noexcept { return irq_mask_; }
    [[nodiscard]] bool HasPendingIrq() const noexcept { return (irq_stat_ & irq_mask_) != 0; }
    [[nodiscard]] const IopTimers& Timers() const noexcept { return timers_; }

    // Bounds-checked IOP RAM access
    [[nodiscard]] u8 Read8(u32 addr) const noexcept {
        const std::size_t off = addr & 0x001FFFFFu;
        return off < ram_.size() ? ram_[off] : 0;
    }
    [[nodiscard]] u32 Read32(u32 addr) const noexcept {
        const std::size_t off = addr & 0x001FFFFFu;
        if (off + 4 > ram_.size()) return 0;
        u32 v = 0;
        std::memcpy(&v, ram_.data() + off, 4);
        return v;
    }
    void Write8(u32 addr, u8 val) noexcept {
        const std::size_t off = addr & 0x001FFFFFu;
        if (off < ram_.size()) ram_[off] = val;
    }
    void Write32(u32 addr, u32 val) noexcept {
        const std::size_t off = addr & 0x001FFFFFu;
        if (off + 4 <= ram_.size()) std::memcpy(ram_.data() + off, &val, 4);
    }

    // R3000A-compatible subset interpreter step. Returns false on unsupported opcode.
    bool StepInstruction() noexcept {
        const u32 raw = Read32(pc_);
        const u32 next_pc = pc_ + 4;
        const u8 op = static_cast<u8>((raw >> 26) & 0x3Fu);
        const u8 rs = static_cast<u8>((raw >> 21) & 0x1Fu);
        const u8 rt = static_cast<u8>((raw >> 16) & 0x1Fu);
        const u8 rd = static_cast<u8>((raw >> 11) & 0x1Fu);
        const u8 sa = static_cast<u8>((raw >> 6) & 0x1Fu);
        const u8 fn = static_cast<u8>(raw & 0x3Fu);
        const u16 uimm = static_cast<u16>(raw & 0xFFFFu);
        const i32 simm = static_cast<i32>(static_cast<i16>(uimm));

        u32 target_pc = next_pc;
        bool ok = true;

        if (op == 0x00) {
            switch (fn) {
                case 0x00: SetGpr(rd, GetGpr(rt) << sa); break;                                  // SLL / NOP
                case 0x02: SetGpr(rd, GetGpr(rt) >> sa); break;                                  // SRL
                case 0x03: SetGpr(rd, static_cast<u32>(static_cast<i32>(GetGpr(rt)) >> sa)); break; // SRA
                case 0x08: target_pc = GetGpr(rs); break;                                        // JR
                case 0x09: target_pc = GetGpr(rs); SetGpr(rd, next_pc); break;                   // JALR
                case 0x10: SetGpr(rd, hi_); break;                                               // MFHI
                case 0x12: SetGpr(rd, lo_); break;                                               // MFLO
                case 0x20:
                case 0x21: SetGpr(rd, GetGpr(rs) + GetGpr(rt)); break;                           // ADD/ADDU
                case 0x22:
                case 0x23: SetGpr(rd, GetGpr(rs) - GetGpr(rt)); break;                           // SUB/SUBU
                case 0x24: SetGpr(rd, GetGpr(rs) & GetGpr(rt)); break;                           // AND
                case 0x25: SetGpr(rd, GetGpr(rs) | GetGpr(rt)); break;                           // OR
                case 0x26: SetGpr(rd, GetGpr(rs) ^ GetGpr(rt)); break;                           // XOR
                case 0x27: SetGpr(rd, ~(GetGpr(rs) | GetGpr(rt))); break;                        // NOR
                case 0x2A: SetGpr(rd, static_cast<i32>(GetGpr(rs)) < static_cast<i32>(GetGpr(rt)) ? 1u : 0u); break; // SLT
                case 0x2B: SetGpr(rd, GetGpr(rs) < GetGpr(rt) ? 1u : 0u); break;                 // SLTU
                default: ok = false; break;
            }
        } else {
            switch (op) {
                case 0x02: target_pc = (next_pc & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2); break; // J
                case 0x03: SetGpr(31, next_pc); target_pc = (next_pc & 0xF0000000u) | ((raw & 0x03FFFFFFu) << 2); break; // JAL
                case 0x04: if (GetGpr(rs) == GetGpr(rt)) target_pc = next_pc + static_cast<u32>(simm << 2); break; // BEQ
                case 0x05: if (GetGpr(rs) != GetGpr(rt)) target_pc = next_pc + static_cast<u32>(simm << 2); break; // BNE
                case 0x08:
                case 0x09: SetGpr(rt, GetGpr(rs) + static_cast<u32>(simm)); break;               // ADDI/ADDIU
                case 0x0A: SetGpr(rt, static_cast<i32>(GetGpr(rs)) < simm ? 1u : 0u); break;     // SLTI
                case 0x0B: SetGpr(rt, GetGpr(rs) < static_cast<u32>(simm) ? 1u : 0u); break;     // SLTIU
                case 0x0C: SetGpr(rt, GetGpr(rs) & uimm); break;                                 // ANDI
                case 0x0D: SetGpr(rt, GetGpr(rs) | uimm); break;                                 // ORI
                case 0x0E: SetGpr(rt, GetGpr(rs) ^ uimm); break;                                 // XORI
                case 0x0F: SetGpr(rt, static_cast<u32>(uimm) << 16); break;                      // LUI
                case 0x20: SetGpr(rt, static_cast<u32>(static_cast<i32>(static_cast<i8>(Read8(GetGpr(rs) + static_cast<u32>(simm)))))); break; // LB
                case 0x23: SetGpr(rt, Read32(GetGpr(rs) + static_cast<u32>(simm))); break;       // LW
                case 0x24: SetGpr(rt, Read8(GetGpr(rs) + static_cast<u32>(simm))); break;        // LBU
                case 0x28: Write8(GetGpr(rs) + static_cast<u32>(simm), static_cast<u8>(GetGpr(rt))); break; // SB
                case 0x2B: Write32(GetGpr(rs) + static_cast<u32>(simm), GetGpr(rt)); break;      // SW
                default: ok = false; break;
            }
        }

        pc_ = target_pc;
        timers_.Tick(1);
        ++steps_executed_;
        return ok;
    }

    std::size_t RunSteps(std::size_t max_steps, u32 sentinel_ra = 0xFFFFFFFCu) noexcept {
        std::size_t count = 0;
        while (count < max_steps && pc_ != sentinel_ra) {
            if (!StepInstruction()) break;
            ++count;
        }
        return count;
    }

    void RegisterModule(IopModuleInfo info) { modules_.push_back(std::move(info)); }
    [[nodiscard]] const IopModuleInfo* FindModule(std::string_view name) const noexcept {
        for (const auto& m : modules_) {
            if (m.name == name) return &m;
        }
        return nullptr;
    }
    [[nodiscard]] const std::vector<IopModuleInfo>& Modules() const noexcept { return modules_; }
    [[nodiscard]] std::size_t RamSize() const noexcept { return ram_.size(); }
    [[nodiscard]] u64 StepsExecuted() const noexcept { return steps_executed_; }

private:
    std::array<u32, 32> gpr_{};
    u32 hi_ = 0;
    u32 lo_ = 0;
    u32 pc_ = 0;
    u32 irq_stat_ = 0;
    u32 irq_mask_ = 0;
    IopTimers timers_{};
    u64 steps_executed_ = 0;
    std::vector<u8> ram_;
    std::vector<IopModuleInfo> modules_;
};

}  // namespace ps2sdk::iop
