#include "ps2sdk/ee/ee_scheduler.hpp"

namespace ps2sdk::ee {

void EeScheduler::Start(GuestAddress entry_pc) noexcept {
    runtime_.ClearBranchState();
    runtime_.SetPc(entry_pc);
    total_instructions_ = 0;
    running_ = true;
}

EeSliceResult EeScheduler::RunSlice(std::size_t instruction_budget,
                                    GuestAddress sentinel_pc) {
    EeSliceResult result;
    result.pc = runtime_.GetPc();
    if (!running_) {
        result.reason = EeSliceStopReason::Stopped;
        return result;
    }

    // A zero-sized slice is a pure query: it must not advance PC, consume a
    // nullified delay slot, accept an interrupt, or mutate guest state.
    if (instruction_budget == 0) {
        result.reason = EeSliceStopReason::BudgetExhausted;
        return result;
    }

    while (result.instructions_executed < instruction_budget) {
        GuestAddress pc = runtime_.GetPc();
        if (runtime_.IsDelaySlotNullified()) {
            runtime_.ClearNullifiedDelaySlot();
            runtime_.SetPc(pc + 4u);
            pc += 4u;
        }
        if (pc == sentinel_pc) {
            running_ = false;
            result.reason = EeSliceStopReason::SentinelReached;
            result.pc = pc;
            return result;
        }

        // Interrupts are sampled at instruction boundaries, never in a delay
        // slot. The EE runtime owns EPC/Cause/Status and vector selection.
        if (!runtime_.IsInDelaySlot() && runtime_.HasAcceptableInterrupt()) {
            if (runtime_.TryAcceptInterrupt()) {
                pc = runtime_.GetPc();
            }
        }

        // Prefer statically recompiled guest functions at known entry points.
        // A generated function executes its complete CFG (including nested
        // DispatchCall operations) and returns through guest $ra. Falling
        // through to the interpreter here would otherwise make the Android
        // session register thousands of generated functions but never run them.
        if (!runtime_.IsInDelaySlot() && runtime_.HasFunction(pc)) {
            const GuestAddress return_pc = runtime_.GetGprU32(31);
            runtime_.DispatchCall(pc);
            ++result.instructions_executed;
            ++total_instructions_;
            runtime_.ClearBranchState();
            runtime_.SetPc(return_pc);
            if (return_pc == sentinel_pc) {
                running_ = false;
                result.reason = EeSliceStopReason::SentinelReached;
                result.pc = return_pc;
                return result;
            }
            continue;
        }

        const u32 raw = runtime_.Read32(pc);
        const bool pending_before = runtime_.IsBranchPending();
        const GuestAddress target_before = runtime_.GetBranchTarget();
        if (!runtime_.StepInterpreter(pc, raw)) {
            running_ = false;
            result.reason = EeSliceStopReason::UnsupportedInstruction;
            result.pc = pc;
            return result;
        }

        ++result.instructions_executed;
        ++total_instructions_;

        if (pending_before) {
            runtime_.ClearBranchState();
            runtime_.SetPc(target_before);
        } else if (raw == 0x42000018u) {
            // ERET sets PC and clears the exception/branch state itself.
        } else {
            runtime_.SetPc(pc + 4u);
        }
    }

    result.reason = EeSliceStopReason::BudgetExhausted;
    result.pc = runtime_.GetPc();
    return result;
}

}  // namespace ps2sdk::ee
