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

class IopRuntime {
public:
    IopRuntime() : ram_(kIopRamSize, 0) {}

    void Reset() {
        gpr_.fill(0);
        pc_ = 0;
        std::fill(ram_.begin(), ram_.end(), u8{0});
        modules_.clear();
    }

    // GPR / PC accessors
    [[nodiscard]] u32 GetGpr(u8 reg) const noexcept { return (reg == 0 || reg >= 32) ? 0u : gpr_[reg]; }
    void SetGpr(u8 reg, u32 val) noexcept { if (reg > 0 && reg < 32) gpr_[reg] = val; }
    [[nodiscard]] u32 GetPc() const noexcept { return pc_; }
    void SetPc(u32 pc) noexcept { pc_ = pc; }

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

    void RegisterModule(IopModuleInfo info) { modules_.push_back(std::move(info)); }
    [[nodiscard]] const IopModuleInfo* FindModule(std::string_view name) const noexcept {
        for (const auto& m : modules_) {
            if (m.name == name) return &m;
        }
        return nullptr;
    }
    [[nodiscard]] const std::vector<IopModuleInfo>& Modules() const noexcept { return modules_; }
    [[nodiscard]] std::size_t RamSize() const noexcept { return ram_.size(); }

private:
    std::array<u32, 32> gpr_{};
    u32 pc_ = 0;
    std::vector<u8> ram_;
    std::vector<IopModuleInfo> modules_;
};

}  // namespace ps2sdk::iop
