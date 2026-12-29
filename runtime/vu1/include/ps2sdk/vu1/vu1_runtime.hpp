#pragma once

#include "ps2sdk/types.hpp"
#include "ps2sdk/vu/vector_unit.hpp"

#include <functional>
#include <span>

namespace ps2sdk::vu1 {

constexpr std::size_t kVu1MicroMemBytes = 16u * 1024u;  // 16 KB VU1 Micro Memory
constexpr std::size_t kVu1DataMemBytes = 16u * 1024u;   // 16 KB VU1 Data Memory

enum class Vu1ExecState : u8 {
    Idle = 0,
    Running = 1,
    StoppedByEBit = 2,
    StoppedByStepLimit = 3,
    StoppedByError = 4,
};

struct Vu1SyncState {
    u16 top = 0;      // Double-buffer TOP register (quadword offset in VU1 data mem)
    u16 tops = 0;     // Working TOPS register
    u16 itop = 0;     // Latched ITOP register
    u16 itops = 0;    // Working ITOPS register
    u64 xgkick_count = 0;
    u64 mscal_count = 0;
    u64 dma_transfers = 0;
    Vu1ExecState exec_state = Vu1ExecState::Idle;
};

// Standalone VU1 runtime module (separate from VU0 macro coprocessor).
// Provides 16 KB micro memory, 16 KB data memory, VIF1 integration hooks,
// double-buffered TOP/TOPS/ITOP/ITOPS registers, DMA1 trigger, and XGKICK callback.
class Vu1Runtime {
public:
    using XgkickCallback = std::function<void(std::span<const u8> gif_packet_bytes)>;

    Vu1Runtime();

    void Reset();

    // Register & memory access (delegated to dedicated VU1 VectorUnit instance, id=1)
    [[nodiscard]] vu::VectorUnit& Core() noexcept { return core_; }
    [[nodiscard]] const vu::VectorUnit& Core() const noexcept { return core_; }

    // VIF1 / double-buffer synchronization registers
    void SetTops(u16 val) noexcept { sync_.tops = static_cast<u16>(val & 0x3FFu); }
    void SetItops(u16 val) noexcept { sync_.itops = static_cast<u16>(val & 0x3FFu); }
    void LatchVif1Registers() noexcept {
        sync_.top = sync_.tops;
        sync_.itop = sync_.itops;
    }
    [[nodiscard]] const Vu1SyncState& SyncState() const noexcept { return sync_; }

    // Upload microprogram via VIF1 MPG (byte offset in 16 KB VU1 micro memory)
    bool UploadMicrocode(u32 byte_offset, std::span<const u32> code_words);

    // Upload data via DMA1 / VIF1 UNPACK (byte offset in 16 KB VU1 data memory)
    bool UploadData(u32 byte_offset, std::span<const u8> bytes);

    // Trigger VU1 micro-execution (e.g., from VIF1 MSCAL / MSCALF / MSCNT)
    std::size_t ExecuteMscal(u32 start_byte_offset, std::size_t max_steps = 4096);

    // XGKICK path 1 integration (forwards quadword-aligned GIF packet from VU1 data memory)
    void SetXgkickCallback(XgkickCallback cb) { xgkick_cb_ = std::move(cb); }
    bool TriggerXgkick(u32 qword_offset, u32 qword_count);

    // DMA1 completion accounting
    void RecordDma1Transfer(u32 byte_offset, std::span<const u8> bytes);

    [[nodiscard]] std::size_t MicroMemSize() const noexcept { return core_.MicroMemSize(); }
    [[nodiscard]] std::size_t DataMemSize() const noexcept { return core_.DataMemSize(); }

private:
    vu::VectorUnit core_;
    Vu1SyncState sync_{};
    XgkickCallback xgkick_cb_;
};

}  // namespace ps2sdk::vu1
