#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"

#include <cstddef>

namespace ps2sdk::ee {

enum class EeSliceStopReason {
    BudgetExhausted,
    SentinelReached,
    UnsupportedInstruction,
    Stopped,
};

struct EeSliceResult {
    std::size_t instructions_executed = 0;
    GuestAddress pc = 0;
    EeSliceStopReason reason = EeSliceStopReason::BudgetExhausted;
};

// Persistent, budgeted EE interpreter scheduler. Unlike RunInterpreter(),
// consecutive slices preserve the guest PC and pending branch-delay state.
// This is an execution-loop foundation, not a cycle-accurate EE/IOP scheduler.
class EeScheduler {
public:
    explicit EeScheduler(EeRuntime& runtime) noexcept : runtime_(runtime) {}

    void Start(GuestAddress entry_pc) noexcept;
    void Stop() noexcept { running_ = false; }
    // Resume at the current guest PC without resetting accumulated accounting.
    void Resume() noexcept { running_ = true; }
    // Resume at the current guest PC without resetting accumulated accounting.
    [[nodiscard]] bool IsRunning() const noexcept { return running_; }
    [[nodiscard]] u64 TotalInstructions() const noexcept { return total_instructions_; }

    EeSliceResult RunSlice(std::size_t instruction_budget,
                           GuestAddress sentinel_pc = 0xFFFFFFFCu);

private:
    EeRuntime& runtime_;
    bool running_ = false;
    u64 total_instructions_ = 0;
};

}  // namespace ps2sdk::ee
