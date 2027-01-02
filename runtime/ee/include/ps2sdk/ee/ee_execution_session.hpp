#pragma once

#include "ps2sdk/ee/ee_scheduler.hpp"
#include "ps2sdk/ee/elf_loader.hpp"

#include <cstddef>
#include <span>

namespace ps2sdk::ee {

// Owns the EE memory/state and connects validated ELF loading to the
// persistent interpreter scheduler. This is a deterministic execution harness;
// it does not initialize IOP, DMAC, VIF/GIF/GS, VU, or SPU2 devices.
class EeExecutionSession {
public:
    explicit EeExecutionSession(std::size_t main_ram_bytes = kMainRamSize)
        : runtime_(main_ram_bytes), scheduler_(runtime_) {}

    [[nodiscard]] Result<GuestAddress> BootElf(
        std::span<const u8> elf_bytes,
        const elf::ElfAnalysisResult& analysis,
        GuestAddress return_sentinel = 0xFFFFFFFCu) {
        scheduler_.Stop();
        runtime_.Reset();
        auto entry = LoadElfImage(runtime_, elf_bytes, analysis);
        if (!entry.Ok()) return entry;
        return_sentinel_ = return_sentinel;
        scheduler_.Start(entry.Value());
        return entry;
    }

    [[nodiscard]] EeSliceResult RunFrame(std::size_t instruction_budget) {
        return scheduler_.RunSlice(instruction_budget, return_sentinel_);
    }

    void Stop() noexcept { scheduler_.Stop(); }
    [[nodiscard]] bool IsRunning() const noexcept { return scheduler_.IsRunning(); }
    [[nodiscard]] EeRuntime& Runtime() noexcept { return runtime_; }
    [[nodiscard]] const EeRuntime& Runtime() const noexcept { return runtime_; }
    [[nodiscard]] const EeScheduler& Scheduler() const noexcept { return scheduler_; }

private:
    EeRuntime runtime_;
    EeScheduler scheduler_;
    GuestAddress return_sentinel_ = 0xFFFFFFFCu;
};

}  // namespace ps2sdk::ee
