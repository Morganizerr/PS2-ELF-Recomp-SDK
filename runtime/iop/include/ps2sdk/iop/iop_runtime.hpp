#pragma once

#include "ps2sdk/types.hpp"

#include <array>
#include <string>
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

    void RegisterModule(IopModuleInfo info) { modules_.push_back(std::move(info)); }
    [[nodiscard]] const std::vector<IopModuleInfo>& Modules() const noexcept { return modules_; }
    [[nodiscard]] std::size_t RamSize() const noexcept { return ram_.size(); }

private:
    std::array<u32, 32> gpr_{};
    u32 pc_ = 0;
    std::vector<u8> ram_;
    std::vector<IopModuleInfo> modules_;
};

}  // namespace ps2sdk::iop
