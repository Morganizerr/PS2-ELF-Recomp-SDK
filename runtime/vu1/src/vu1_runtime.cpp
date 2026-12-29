#include "ps2sdk/vu1/vu1_runtime.hpp"

#include <cstring>
#include <vector>

namespace ps2sdk::vu1 {

Vu1Runtime::Vu1Runtime()
    : core_(1u, kVu1MicroMemBytes, kVu1DataMemBytes) {
    Reset();
}

void Vu1Runtime::Reset() {
    core_.Reset();
    sync_ = Vu1SyncState{};
}

bool Vu1Runtime::UploadMicrocode(u32 byte_offset, std::span<const u32> code_words) {
    if (code_words.empty()) return true;
    std::vector<u8> bytes(code_words.size() * 4u);
    std::memcpy(bytes.data(), code_words.data(), bytes.size());
    return core_.LoadMicroprogram(byte_offset, bytes);
}

bool Vu1Runtime::UploadData(u32 byte_offset, std::span<const u8> bytes) {
    if (byte_offset > core_.DataMemSize() || bytes.size() > core_.DataMemSize() - byte_offset) {
        return false;
    }
    for (std::size_t i = 0; i + 4 <= bytes.size(); i += 4) {
        u32 word = 0;
        std::memcpy(&word, bytes.data() + i, 4);
        core_.WriteData32(byte_offset + static_cast<u32>(i), word);
    }
    return true;
}

std::size_t Vu1Runtime::ExecuteMscal(u32 start_byte_offset, std::size_t max_steps) {
    LatchVif1Registers();
    ++sync_.mscal_count;
    sync_.exec_state = Vu1ExecState::Running;

    if (start_byte_offset + 8u > core_.MicroMemSize()) {
        sync_.exec_state = Vu1ExecState::StoppedByError;
        return 0;
    }

    const std::size_t steps = core_.RunMicroProgram(start_byte_offset, max_steps);
    if (!core_.GetStatusFlags().running) {
        sync_.exec_state = Vu1ExecState::StoppedByEBit;
    } else if (steps >= max_steps) {
        sync_.exec_state = Vu1ExecState::StoppedByStepLimit;
    } else {
        sync_.exec_state = Vu1ExecState::Idle;
    }
    return steps;
}

bool Vu1Runtime::TriggerXgkick(u32 qword_offset, u32 qword_count) {
    const std::size_t byte_off = static_cast<std::size_t>(qword_offset) * 16u;
    const std::size_t byte_len = static_cast<std::size_t>(qword_count) * 16u;
    if (byte_off > core_.DataMemSize() || byte_len > core_.DataMemSize() - byte_off || qword_count == 0) {
        return false;
    }

    ++sync_.xgkick_count;
    if (xgkick_cb_) {
        std::vector<u8> pkt(byte_len, 0);
        for (std::size_t i = 0; i + 4 <= byte_len; i += 4) {
            const u32 w = core_.ReadData32(static_cast<u32>(byte_off + i));
            std::memcpy(pkt.data() + i, &w, 4);
        }
        xgkick_cb_(pkt);
    }
    return true;
}

void Vu1Runtime::RecordDma1Transfer(u32 byte_offset, std::span<const u8> bytes) {
    if (UploadData(byte_offset, bytes)) {
        ++sync_.dma_transfers;
    }
}

}  // namespace ps2sdk::vu1
