#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <span>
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
    u32 entry_point = 0;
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

    // Copy a byte range into IOP RAM without wrapping across the 2 MiB boundary.
    bool WriteBytes(u32 addr, std::span<const u8> bytes) noexcept {
        if (addr > kIopRamSize || bytes.size() > kIopRamSize - addr) return false;
        if (!bytes.empty()) std::memcpy(ram_.data() + addr, bytes.data(), bytes.size());
        return true;
    }

    bool ReadBytes(u32 addr, std::span<u8> out) const noexcept {
        if (addr > kIopRamSize || out.size() > kIopRamSize - addr) return false;
        if (!out.empty()) std::memcpy(out.data(), ram_.data() + addr, out.size());
        return true;
    }

    // Load a little-endian ELF32/MIPS executable image into the IOP address space.
    // This maps PT_LOAD segments and zero-fills BSS; it does not execute IRX init
    // routines or apply unsupported relocations. Callers must not report the
    // module as running until relocation/entry execution is implemented.
    bool LoadElfModule(std::string name, std::span<const u8> image,
                       IopModuleInfo* loaded = nullptr, std::string* error = nullptr) {
        const auto fail = [&](const char* message) {
            if (error != nullptr) *error = message;
            return false;
        };
        if (image.size() < 52u) return fail("IOP ELF is shorter than ELF32 header");
        if (image[0] != 0x7Fu || image[1] != 'E' || image[2] != 'L' || image[3] != 'F')
            return fail("Invalid ELF magic");
        if (image[4] != 1u || image[5] != 1u || image[6] != 1u)
            return fail("IOP loader requires ELF32 little-endian version 1");

        const auto rd16 = [&](std::size_t off) -> u16 {
            return static_cast<u16>(image[off]) |
                   static_cast<u16>(static_cast<u16>(image[off + 1u]) << 8u);
        };
        const auto rd32 = [&](std::size_t off) -> u32 {
            return static_cast<u32>(image[off]) |
                   (static_cast<u32>(image[off + 1u]) << 8u) |
                   (static_cast<u32>(image[off + 2u]) << 16u) |
                   (static_cast<u32>(image[off + 3u]) << 24u);
        };

        constexpr u16 kElfMachineMips = 8u;
        constexpr u32 kPtLoad = 1u;
        if (rd16(18u) != kElfMachineMips) return fail("ELF machine is not MIPS");
        const u32 entry = rd32(24u);
        const u32 phoff = rd32(28u);
        const u16 ehsize = rd16(40u);
        const u16 phentsize = rd16(42u);
        const u16 phnum = rd16(44u);
        if (ehsize < 52u || phentsize < 32u || phnum == 0u)
            return fail("Invalid ELF program-header metadata");
        const u64 table_end = static_cast<u64>(phoff) + static_cast<u64>(phentsize) * phnum;
        if (table_end > image.size()) return fail("ELF program-header table exceeds image");

        struct Segment { u32 addr; u32 memsz; u32 offset; u32 filesz; };
        std::vector<Segment> segments;
        segments.reserve(phnum);
        u32 total = 0;
        bool entry_in_segment = false;
        for (u16 i = 0; i < phnum; ++i) {
            const std::size_t ph = static_cast<std::size_t>(phoff) +
                                   static_cast<std::size_t>(i) * phentsize;
            if (rd32(ph) != kPtLoad) continue;
            const u32 offset = rd32(ph + 4u);
            const u32 vaddr = rd32(ph + 8u);
            const u32 filesz = rd32(ph + 16u);
            const u32 memsz = rd32(ph + 20u);
            if (filesz > memsz) return fail("PT_LOAD filesz exceeds memsz");
            if (static_cast<u64>(offset) + filesz > image.size())
                return fail("PT_LOAD file range exceeds ELF image");
            if (static_cast<u64>(vaddr) + memsz > kIopRamSize)
                return fail("PT_LOAD segment is outside 2 MiB IOP RAM");
            if (memsz == 0u) continue;
            if (memsz > kIopRamSize - total) return fail("Total PT_LOAD memory exceeds 2 MiB IOP RAM");
            segments.push_back(Segment{vaddr, memsz, offset, filesz});
            total += memsz;
            if (entry >= vaddr && static_cast<u64>(entry) < static_cast<u64>(vaddr) + memsz)
                entry_in_segment = true;
        }
        if (segments.empty()) return fail("ELF contains no non-empty PT_LOAD segments");
        if (!entry_in_segment) return fail("ELF entry point is not inside a loaded segment");

        // Validate all segments before mutating RAM, then map and clear BSS.
        for (const auto& seg : segments) {
            if (seg.filesz != 0u)
                std::memcpy(ram_.data() + seg.addr, image.data() + seg.offset, seg.filesz);
            if (seg.memsz > seg.filesz)
                std::fill(ram_.begin() + static_cast<std::ptrdiff_t>(seg.addr + seg.filesz),
                          ram_.begin() + static_cast<std::ptrdiff_t>(seg.addr + seg.memsz), u8{0});
        }
        IopModuleInfo info{std::move(name), segments.front().addr, total, false, entry};
        modules_.push_back(info);
        if (loaded != nullptr) *loaded = info;
        if (error != nullptr) error->clear();
        return true;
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
