#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/homelab/perf_monitor.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ps2sdk::homelab {

enum class SessionState : u8 {
    Idle = 0,
    Loaded,
    Running,
    Paused,
    Stopped,
    Error,
};

enum PadButton : u16 {
    kPadSelect   = 1u << 0,
    kPadL3       = 1u << 1,
    kPadR3       = 1u << 2,
    kPadStart    = 1u << 3,
    kPadUp       = 1u << 4,
    kPadRight    = 1u << 5,
    kPadDown     = 1u << 6,
    kPadLeft     = 1u << 7,
    kPadL2       = 1u << 8,
    kPadR2       = 1u << 9,
    kPadL1       = 1u << 10,
    kPadR1       = 1u << 11,
    kPadTriangle = 1u << 12,
    kPadCircle   = 1u << 13,
    kPadCross    = 1u << 14,
    kPadSquare   = 1u << 15,
};

struct PadState {
    u16 buttons_active_high = 0;  // 1 = pressed (convenience)
    u8 lx = 128, ly = 128, rx = 128, ry = 128;

    void SetButton(u16 mask, bool pressed) noexcept {
        if (pressed) buttons_active_high |= mask;
        else buttons_active_high &= static_cast<u16>(~mask);
    }

    // PS2 DualShock 2 wire format is active-low (0 = pressed)
    [[nodiscard]] u16 ActiveLowMask() const noexcept {
        return static_cast<u16>(~buttons_active_high);
    }
};

struct IntcState {
    u32 stat = 0;
    u32 mask = 0;
    void Raise(u32 bit) noexcept { stat |= bit; }
    void Ack(u32 bit) noexcept { stat &= ~bit; }
    [[nodiscard]] bool Pending() const noexcept { return (stat & mask) != 0u; }
};

struct EeTimers {
    std::array<u32, 4> count{};
    void Tick(u32 cycles) noexcept {
        for (auto& c : count) c += cycles;
    }
};

struct DebugLogEntry {
    std::string category;  // ELF, RECOMP, RUNTIME, GPU, INPUT, TEST, ERROR
    std::string message;
};

struct HomebrewSessionConfig {
    u32 fb_width = 640;
    u32 fb_height = 448;
    std::string aspect_mode = "4:3";  // "4:3", "16:9", "stretch"
    std::string backend_name = "Software GS / Vulkan 1.1";
};

class HomebrewSession {
public:
    static constexpr std::size_t kMaxLogs = 512;

    HomebrewSession() {
        bridge_.Init(
            config_.fb_width, config_.fb_height,
            [this](GuestAddress a) { return ee_.Read32(a); },
            [this](GuestAddress a) { return ee_.Read64(a); });
        Log("RUNTIME", "HomebrewSession initialized (EE 32MB, IOP 2MB, GS 640x448, SPU2, SIF, Pad)");
    }

    void ResetAll() {
        ee_.Reset();
        iop_.Reset();
        spu2_ = spu2::Spu2State{};
        sif_ = sif::SifInterface{};
        intc_ = IntcState{};
        timers_ = EeTimers{};
        pad_ = PadState{};
        perf_.Reset();
        bridge_.Init(
            config_.fb_width, config_.fb_height,
            [this](GuestAddress a) { return ee_.Read32(a); },
            [this](GuestAddress a) { return ee_.Read64(a); });
        instructions_executed_ = 0;
        frames_executed_ = 0;
        last_error_.clear();
        entry_point_ = 0;
        loaded_segments_ = 0;
        loaded_bytes_ = 0;
        loaded_name_.clear();
        elf_loaded_ = false;
        state_ = SessionState::Idle;
    }

    bool ConfigureResolution(u32 w, u32 h, const std::string& aspect_mode) {
        if (w < 64 || h < 64 || w > 1920 || h > 1080) return false;
        config_.fb_width = w;
        config_.fb_height = h;
        config_.aspect_mode = aspect_mode;
        bridge_.Init(
            w, h,
            [this](GuestAddress a) { return ee_.Read32(a); },
            [this](GuestAddress a) { return ee_.Read64(a); });
        Log("GPU", "Configured preview resolution " + std::to_string(w) + "x" +
                       std::to_string(h) + " (" + aspect_mode + ")");
        return true;
    }

    bool LoadElfFromFile(const std::string& path) {
        std::ifstream ifs(path, std::ios::binary | std::ios::ate);
        if (!ifs) {
            SetError("ELF", "Cannot open file: " + path);
            return false;
        }
        const std::streamsize sz = ifs.tellg();
        if (sz <= 0 || sz > 64 * 1024 * 1024) {
            SetError("ELF", "Invalid file size for ELF: " + std::to_string(sz));
            return false;
        }
        ifs.seekg(0, std::ios::beg);
        std::vector<u8> buf(static_cast<std::size_t>(sz));
        if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
            SetError("ELF", "Failed reading ELF bytes: " + path);
            return false;
        }
        return LoadElfBuffer(buf, path);
    }

    bool LoadElfBuffer(std::span<const u8> buf, const std::string& label = "memory.elf") {
        ResetAll();
        cached_elf_.assign(buf.begin(), buf.end());
        loaded_name_ = label;

        const auto res = elf::ElfAnalyzer::AnalyzeBuffer(buf);
        if (!res.Ok()) {
            SetError("ELF", "ELF analysis failed: " + res.GetError().message);
            return false;
        }

        const auto& info = res.Value();
        entry_point_ = info.header.entry;

        // Parse ELF32 LE program headers and map PT_LOAD segments into EE 32 MB RAM
        if (buf.size() < 52) {
            SetError("ELF", "ELF32 header truncated (< 52 bytes)");
            return false;
        }
        u32 e_phoff = 0;
        u16 e_phentsize = 0, e_phnum = 0;
        std::memcpy(&e_phoff, buf.data() + 28, 4);
        std::memcpy(&e_phentsize, buf.data() + 42, 2);
        std::memcpy(&e_phnum, buf.data() + 44, 2);

        std::size_t seg_count = 0;
        std::size_t total_mapped = 0;
        for (u16 i = 0; i < e_phnum; ++i) {
            const std::size_t off = static_cast<std::size_t>(e_phoff) + static_cast<std::size_t>(i) * e_phentsize;
            if (off + 32 > buf.size()) break;
            u32 p_type = 0, p_offset = 0, p_vaddr = 0, p_filesz = 0, p_memsz = 0;
            std::memcpy(&p_type, buf.data() + off + 0, 4);
            std::memcpy(&p_offset, buf.data() + off + 4, 4);
            std::memcpy(&p_vaddr, buf.data() + off + 8, 4);
            std::memcpy(&p_filesz, buf.data() + off + 16, 4);
            std::memcpy(&p_memsz, buf.data() + off + 20, 4);
            if (p_type != 1u) continue;  // PT_LOAD
            if (p_offset + p_filesz > buf.size()) {
                SetError("ELF", "PT_LOAD segment exceeds ELF file bounds");
                return false;
            }
            const u32 masked_vaddr = p_vaddr & 0x01FFFFFFu;
            if (masked_vaddr + p_memsz > 32u * 1024u * 1024u) {
                SetError("ELF", "PT_LOAD segment exceeds 32 MB EE RAM");
                return false;
            }
            for (u32 b = 0; b < p_filesz; ++b) {
                ee_.Write8(masked_vaddr + b, buf[p_offset + b]);
            }
            for (u32 b = p_filesz; b < p_memsz; ++b) {
                ee_.Write8(masked_vaddr + b, 0u);
            }
            ++seg_count;
            total_mapped += p_memsz;
        }

        if (seg_count == 0) {
            SetError("ELF", "No PT_LOAD executable segments found in ELF");
            return false;
        }

        ee_.SetPc(entry_point_);
        ee_.SetGprU32(29, 0x01FFFF00u);  // Default stack pointer inside EE 32 MB RAM
        ee_.SetGprU32(31, 0xFFFFFFFCu);  // Sentinel RA to halt cleanly on return

        loaded_segments_ = seg_count;
        loaded_bytes_ = total_mapped;
        elf_loaded_ = true;
        state_ = SessionState::Loaded;

        std::ostringstream oss;
        oss << "Loaded ELF: " << label
            << " | entry=0x" << std::hex << entry_point_ << std::dec
            << " | segments=" << seg_count
            << " | mapped=" << total_mapped << " B";
        Log("ELF", oss.str());
        return true;
    }

    [[nodiscard]] bool CanRun() const noexcept {
        return elf_loaded_ && loaded_segments_ > 0 && (entry_point_ & 0x01FFFFFFu) < 32u * 1024u * 1024u;
    }

    bool Start() {
        if (!CanRun()) {
            SetError("RUNTIME", "Cannot run: no valid ELF32 loaded with mapped PT_LOAD segments.");
            return false;
        }
        last_error_.clear();
        state_ = SessionState::Running;
        perf_.BeginSession();
        Log("RUNTIME", "Execution started at PC=0x" + ToHex(ee_.GetPc()));
        return true;
    }

    void Pause() {
        if (state_ == SessionState::Running) {
            state_ = SessionState::Paused;
            perf_.EndSession();
            Log("RUNTIME", "Execution paused at PC=0x" + ToHex(ee_.GetPc()));
        }
    }

    void Resume() {
        if (state_ == SessionState::Paused && CanRun()) {
            state_ = SessionState::Running;
            perf_.BeginSession();
            Log("RUNTIME", "Execution resumed at PC=0x" + ToHex(ee_.GetPc()));
        }
    }

    void Stop() {
        if (state_ == SessionState::Running || state_ == SessionState::Paused) {
            state_ = SessionState::Stopped;
            perf_.EndSession();
            Log("RUNTIME", "Execution stopped after " + std::to_string(instructions_executed_) + " instructions");
        }
    }

    bool Restart() {
        if (cached_elf_.empty()) {
            SetError("RUNTIME", "Cannot restart: no cached ELF loaded.");
            return false;
        }
        const std::vector<u8> copy = cached_elf_;
        const std::string name = loaded_name_;
        if (!LoadElfBuffer(copy, name)) return false;
        return Start();
    }

    // Executes one real frame of R5900 instructions (no fake loop, no silent NOPs).
    // Returns false if execution halted cleanly or hit an honest unsupported instruction/error.
    bool StepFrame(std::size_t max_steps = 20000) {
        if (state_ != SessionState::Running) return false;
        perf_.BeginFrame();

        // Sync pad state into memory-mapped scratch address (0x01FFFE00) for homebrew polling
        ee_.Write16(0x01FFFE00u, pad_.ActiveLowMask());
        ee_.Write8(0x01FFFE02u, pad_.lx);
        ee_.Write8(0x01FFFE03u, pad_.ly);

        std::size_t steps = 0;
        bool ok = true;
        while (steps < max_steps) {
            const u32 pc = ee_.GetPc();
            if (pc == 0xFFFFFFFCu) {
                Log("RUNTIME", "Program returned cleanly to sentinel RA after " +
                                   std::to_string(instructions_executed_) + " insns");
                state_ = SessionState::Stopped;
                perf_.EndSession();
                ok = false;
                break;
            }
            const u32 raw = ee_.Read32(pc);
            const auto d = mips::R5900Decoder::Decode(pc, raw);
            if (!d.is_supported) {
                SetError("ERROR", "Unsupported R5900 instruction at PC=0x" + ToHex(pc) +
                                      " raw=0x" + ToHex(raw) + " (" + d.note + ")");
                state_ = SessionState::Error;
                perf_.EndSession();
                ok = false;
                break;
            }

            const bool was_branch_pending = ee_.IsBranchPending();
            const GuestAddress pending_target = ee_.GetBranchTarget();

            if (!ee_.StepInterpreter(pc, raw)) {
                SetError("ERROR", "Runtime trap executing PC=0x" + ToHex(pc) + " raw=0x" + ToHex(raw));
                state_ = SessionState::Error;
                perf_.EndSession();
                ok = false;
                break;
            }

            ++steps;
            ++instructions_executed_;
            timers_.Tick(1);

            if (was_branch_pending) {
                ee_.ClearBranchState();
                ee_.SetPc(pending_target);
            } else {
                ee_.SetPc(pc + 4u);
            }
        }

        // Raise VBlank INTC bit at frame boundary
        intc_.Raise(1u << 2);
        bridge_.PresentFrame();
        ++frames_executed_;
        perf_.EndFrame();
        return ok;
    }

    void SetPadButton(u16 mask, bool pressed) noexcept {
        pad_.SetButton(mask, pressed);
    }

    void SetPadMask(u16 active_high_mask) noexcept {
        pad_.buttons_active_high = active_high_mask;
    }

    [[nodiscard]] std::vector<u32> GetFramebufferArgb() const {
        const auto& fb = bridge_.Gs().framebuffer;
        std::vector<u32> argb(fb.size());
        for (std::size_t i = 0; i < fb.size(); ++i) {
            const u32 c = fb[i];
            const u32 r = (c >> 0) & 0xFFu;
            const u32 g = (c >> 8) & 0xFFu;
            const u32 b = (c >> 16) & 0xFFu;
            const u32 a = (c >> 24) & 0xFFu;
            argb[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
        return argb;
    }

    void Log(const std::string& category, const std::string& message) {
        if (logs_.size() >= kMaxLogs) logs_.pop_front();
        logs_.push_back(DebugLogEntry{category, message});
    }

    void ClearLogs() { logs_.clear(); }

    [[nodiscard]] std::string FormatDebugLog(const std::string& filter = "") const {
        std::ostringstream oss;
        for (const auto& e : logs_) {
            const std::string line = "[" + e.category + "] " + e.message;
            if (filter.empty() || line.find(filter) != std::string::npos) {
                oss << line << "\n";
            }
        }
        return oss.str();
    }

    [[nodiscard]] std::string FormatStatusReport() const {
        const auto p = perf_.Capture(instructions_executed_, config_.backend_name);
        std::ostringstream oss;
        oss << "=== Homebrew Lab Status (v0.9.0) ===\n"
            << "State:                " << StateName() << "\n"
            << "Loaded ELF:           " << (elf_loaded_ ? loaded_name_ : "(none)") << "\n"
            << "Can Run:              " << (CanRun() ? "YES" : "NO") << "\n"
            << "Entry Point:          0x" << ToHex(entry_point_) << "\n"
            << "Mapped Segments:      " << loaded_segments_ << " (" << loaded_bytes_ << " B)\n"
            << "Resolution / Aspect:  " << config_.fb_width << "x" << config_.fb_height
            << " (" << config_.aspect_mode << ")\n"
            << "Current PC:           0x" << ToHex(ee_.GetPc()) << "\n"
            << "Instructions Exec:    " << instructions_executed_ << "\n"
            << "Frames Executed:      " << frames_executed_ << "\n"
            << "Measured FPS:         " << p.fps << "\n"
            << "Last Frame Time:      " << p.frame_time_ms << " ms\n"
            << "Process RSS RAM:      " << (p.rss_bytes / (1024u * 1024u)) << " MB\n"
            << "INTC Stat / Mask:     0x" << ToHex(intc_.stat) << " / 0x" << ToHex(intc_.mask) << "\n"
            << "Pad Active-High:      0x" << ToHex(pad_.buttons_active_high) << "\n"
            << "GS Draw Calls:        " << bridge_.Gs().draw_calls << "\n"
            << "SPU2 Frames Mixed:    " << spu2_.frames_mixed << "\n";
        if (!last_error_.empty()) {
            oss << "Last Error:           " << last_error_ << "\n";
        }
        return oss.str();
    }

    [[nodiscard]] const char* StateName() const noexcept {
        switch (state_) {
            case SessionState::Idle:    return "IDLE";
            case SessionState::Loaded:  return "LOADED";
            case SessionState::Running: return "RUNNING";
            case SessionState::Paused:  return "PAUSED";
            case SessionState::Stopped: return "STOPPED";
            case SessionState::Error:   return "ERROR";
        }
        return "UNKNOWN";
    }

    [[nodiscard]] SessionState State() const noexcept { return state_; }
    [[nodiscard]] const std::string& LastError() const noexcept { return last_error_; }
    [[nodiscard]] u64 InstructionsExecuted() const noexcept { return instructions_executed_; }
    [[nodiscard]] u64 FramesExecuted() const noexcept { return frames_executed_; }
    [[nodiscard]] const HomebrewSessionConfig& Config() const noexcept { return config_; }
    [[nodiscard]] const RealPerfMonitor& Perf() const noexcept { return perf_; }
    [[nodiscard]] ee::EeRuntime& Ee() noexcept { return ee_; }
    [[nodiscard]] iop::IopRuntime& Iop() noexcept { return iop_; }
    [[nodiscard]] gs::GraphicsBridge& Bridge() noexcept { return bridge_; }
    [[nodiscard]] spu2::Spu2State& Spu2() noexcept { return spu2_; }
    [[nodiscard]] sif::SifInterface& Sif() noexcept { return sif_; }
    [[nodiscard]] const PadState& Pad() const noexcept { return pad_; }

private:
    void SetError(const std::string& category, const std::string& msg) {
        last_error_ = msg;
        Log(category, "ERROR: " + msg);
    }

    static std::string ToHex(u32 v) {
        std::ostringstream oss;
        oss << std::hex << v;
        return oss.str();
    }

    HomebrewSessionConfig config_{};
    SessionState state_ = SessionState::Idle;
    ee::EeRuntime ee_;
    iop::IopRuntime iop_;
    gs::GraphicsBridge bridge_;
    spu2::Spu2State spu2_;
    sif::SifInterface sif_;
    IntcState intc_;
    EeTimers timers_;
    PadState pad_;
    RealPerfMonitor perf_;
    std::deque<DebugLogEntry> logs_;
    std::vector<u8> cached_elf_;
    std::string loaded_name_;
    std::string last_error_;
    u32 entry_point_ = 0;
    std::size_t loaded_segments_ = 0;
    std::size_t loaded_bytes_ = 0;
    u64 instructions_executed_ = 0;
    u64 frames_executed_ = 0;
    bool elf_loaded_ = false;
};

}  // namespace ps2sdk::homelab
