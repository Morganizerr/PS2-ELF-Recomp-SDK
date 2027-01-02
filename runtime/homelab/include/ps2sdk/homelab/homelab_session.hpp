#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/homelab/disc_session.hpp"
#include "ps2sdk/homelab/ee_syscalls.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/iop/irx_loader.hpp"
#include "ps2sdk/homelab/perf_monitor.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <atomic>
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
    // PS2 INTC_MASK uses write-one-to-toggle semantics.
    void ToggleMask(u32 bits) noexcept { mask ^= bits; }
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
        InstallMmioHooks();
        InstallSyscallHook();
        Log("RUNTIME", "HomebrewSession initialized (EE 32MB, IOP 2MB, GS 640x448, DMAC MMIO, SPU2, SIF, Pad)");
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
        mounted_disc_path_.clear();
        mounted_boot_path_.clear();
        elf_loaded_ = false;
        dmac_writes_ = 0;
        gs_writes_ = 0;
        hotspot_pc_ = 0;
        in_dmac_irq_ = false;
        irq_saved_pc_ = 0;
        sif0_irq_dispatched_ = 0;
        sif0_irq_returned_ = 0;
        last_sif0_sub_addr_ = 0;
        last_sif0_post_psize_ = 0;
        hotspot_raw_ = 0;
        hotspot_hits_ = 0;
        last_frame_steps_ = 0;
        recent_syscalls_.clear();
        syscalls_.Reset();
        InstallMmioHooks();
        InstallSyscallHook();
        state_ = SessionState::Idle;
    }

    void RefreshIntcCop0Line() noexcept {
        constexpr u32 kCauseExternalInterrupt2 = 1u << 10;
        u32 cause = ee_.GetCop0(13u);
        if (intc_.Pending()) cause |= kCauseExternalInterrupt2;
        else cause &= ~kCauseExternalInterrupt2;
        ee_.SetCop0(13u, cause);
    }

    void InstallMmioHooks() {
        bridge_.SetDmacInterruptCallback([this](bool asserted) {
            if (asserted) intc_.Raise(1u << 7); // DMAC interrupt source
            RefreshIntcCop0Line();
        });
        ee_.SetMmioReadCallback([this](GuestAddress addr, u64& value, u32 width_bytes) -> bool {
            if (width_bytes != 4u) return false;
            const u32 p = addr & 0x1FFFFFFFu;
            if (p == 0x1000F000u) { value = intc_.stat; return true; }
            if (p == 0x1000F010u) { value = intc_.mask; return true; }
            u32 v32 = 0;
            if (!bridge_.ReadDmacMmio32(p, v32)) return false;
            value = v32;
            return true;
        });
        ee_.SetMmioWriteCallback([this](GuestAddress addr, u64 value, u32 width_bytes) -> bool {
            const u32 p = addr & 0x1FFFFFFFu;
            const u32 v32 = static_cast<u32>(value & 0xFFFFFFFFu);
            if (width_bytes == 4u && p == 0x1000F000u) {
                intc_.Ack(v32);
                RefreshIntcCop0Line();
                return true;
            }
            if (width_bytes == 4u && p == 0x1000F010u) {
                intc_.ToggleMask(v32);
                RefreshIntcCop0Line();
                return true;
            }
            if (p >= 0x10008000u && p <= 0x1000EFFFu) {
                ++dmac_writes_;
                if (width_bytes == 4u && bridge_.WriteDmacMmio32(p, v32)) return true;
            }
            if (p >= 0x12000000u && p <= 0x120010FFu) ++gs_writes_;
            // GS BGCOLOR privileged register
            if (p == 0x120000E0u && width_bytes >= 4u) {
                const u32 r = v32 & 0xFFu;
                const u32 g = (v32 >> 8) & 0xFFu;
                const u32 b = (v32 >> 16) & 0xFFu;
                bridge_.Gs().ClearFramebuffer(0xFF000000u | (b << 16) | (g << 8) | r);
                return true;
            }
            return false;
        });
        RefreshIntcCop0Line();
    }

    void InstallSyscallHook() {
        syscalls_.SetLogCallback([this](const std::string& cat, const std::string& msg) {
            Log(cat, msg);
        });
        syscalls_.SetIntcMaskCallback([this](u32 bit, bool enable) {
            if (enable) intc_.mask |= bit;
            else intc_.mask &= ~bit;
            RefreshIntcCop0Line();
        });
        syscalls_.IopRpcMutable().AttachDiscSession(&disc_session_);
        syscalls_.IopRpcMutable().AttachIopLoader(&iop_, &irx_loader_);
        syscalls_.SetExitCallback([this](i32 code) {
            Log("RUNTIME", "EE SYSCALL Exit(" + std::to_string(code) + ") halted execution cleanly");
            state_ = SessionState::Stopped;
            perf_.EndSession();
        });
        ee_.SetSyscallHandler([this](ee::EeRuntime& rt, GuestAddress pc, u32 syscall_id) {
            syscalls_.Dispatch(rt, pc, syscall_id);
            if (recent_syscalls_.size() >= 5u) recent_syscalls_.pop_front();
            recent_syscalls_.push_back("0x" + ToHex(syscall_id) + "(" + syscalls_.LastSyscallName() + ")");
        });
    }

    static std::vector<u8> BuildDemoSpriteElf() {
        // Real R5900 machine code that writes a valid GIF A+D SPRITE packet to 0x00110000,
        // clears GS BGCOLOR via 0x120000E0, and kicks DMAC CH2 (0x1000A000) via hardware MMIO.
        std::vector<u32> code;
        auto emit_lui = [&](u8 rt, u16 imm) { code.push_back((0x0Fu << 26) | (u32(rt) << 16) | imm); };
        auto emit_ori = [&](u8 rt, u8 rs, u16 imm) { code.push_back((0x0Du << 26) | (u32(rs) << 21) | (u32(rt) << 16) | imm); };
        auto emit_sw  = [&](u8 rt, u8 base, i16 off) { code.push_back((0x2Bu << 26) | (u32(base) << 21) | (u32(rt) << 16) | u16(off)); };
        auto emit_li32 = [&](u8 rt, u32 val) {
            emit_lui(rt, u16(val >> 16));
            if ((val & 0xFFFFu) != 0u) emit_ori(rt, rt, u16(val & 0xFFFFu));
        };
        auto emit_store32 = [&](u8 addr_reg, i16 off, u32 val) {
            emit_li32(9, val);
            emit_sw(9, addr_reg, off);
        };
        auto emit_store64 = [&](u8 addr_reg, i16 off, u64 val) {
            emit_store32(addr_reg, off, u32(val & 0xFFFFFFFFull));
            emit_store32(addr_reg, i16(off + 4), u32(val >> 32));
        };

        // 1. Set GS BGCOLOR (0x120000E0) to dark slate #121418
        emit_li32(8, 0x120000E0u);
        emit_store32(8, 0, 0x00181412u);

        // 2. Write 9-QWC GIF A+D packet at 0x00110000 drawing 2 overlapping sprites (Amber + Cyan)
        const u32 pkt_addr = 0x00110000u;
        emit_li32(8, pkt_addr);
        auto pack_xyz = [](u32 x, u32 y, u32 z) -> u64 {
            return (static_cast<u64>(x << 4) & 0xFFFFull) |
                   ((static_cast<u64>(y << 4) & 0xFFFFull) << 16) |
                   (static_cast<u64>(z) << 32);
        };
        const u64 gif_tag_sprite = 8ull | (1ull << 15) | (1ull << 46) | (6ull << 47) | (1ull << 60);
        // QWC 0: GIFtag (NLOOP=8, EOP=1, PRE=1, PRIM=SPRITE(6), FLG=PACKED, NREG=1, REGS=A+D(0x0E))
        emit_store64(8, 0,  gif_tag_sprite);
        emit_store64(8, 8,  0x0Eull);
        // Sprite 1: Amber rectangle (120,90)-(340,290)
        emit_store64(8, 16, 6ull);  emit_store64(8, 24, 0x00ull);
        emit_store64(8, 32, 0xFF0B9EF5ull); emit_store64(8, 40, 0x01ull);
        emit_store64(8, 48, pack_xyz(120, 90, 100));  emit_store64(8, 56, 0x05ull);
        emit_store64(8, 64, pack_xyz(340, 290, 100)); emit_store64(8, 72, 0x05ull);
        // Sprite 2: Teal rectangle (280,160)-(520,360)
        emit_store64(8, 80, 6ull);  emit_store64(8, 88, 0x00ull);
        emit_store64(8, 96, 0xFFB0C94Eull); emit_store64(8, 104, 0x01ull);
        emit_store64(8, 112, pack_xyz(280, 160, 200)); emit_store64(8, 120, 0x05ull);
        emit_store64(8, 128, pack_xyz(520, 360, 200)); emit_store64(8, 136, 0x05ull);

        // 3. Kick DMAC CH2 (GIF) via MMIO: MADR=0x00110000, QWC=9, CHCR=0x101 (STR=1, normal)
        emit_li32(8, 0x1000A000u);
        emit_store32(8, 0x10, pkt_addr);
        emit_store32(8, 0x20, 9u);
        emit_store32(8, 0x00, 0x101u);

        // 4. Return cleanly to sentinel RA
        code.push_back(0x03E00008u);  // jr $ra
        code.push_back(0x00000000u);  // nop

        const u32 load_addr = 0x00100000u;
        const u32 code_off = 0x100u;
        const u32 code_sz = static_cast<u32>(code.size() * 4u);
        std::vector<u8> elf(code_off + code_sz, 0);
        auto put16 = [&](std::size_t off, u16 v) { std::memcpy(elf.data() + off, &v, 2); };
        auto put32 = [&](std::size_t off, u32 v) { std::memcpy(elf.data() + off, &v, 4); };

        elf[0] = 0x7Fu; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F';
        elf[4] = 1; elf[5] = 1; elf[6] = 1;
        put16(16, 2); put16(18, 8); put32(20, 1);
        put32(24, load_addr); put32(28, 52);
        put16(40, 52); put16(42, 32); put16(44, 1);
        put32(52 + 0, 1); put32(52 + 4, code_off); put32(52 + 8, load_addr);
        put32(52 + 12, load_addr); put32(52 + 16, code_sz); put32(52 + 20, code_sz);
        put32(52 + 24, 5); put32(52 + 28, 0x10);
        for (std::size_t i = 0; i < code.size(); ++i) put32(code_off + i * 4u, code[i]);
        return elf;
    }

    bool LoadDemoElf() {
        return LoadElfBuffer(BuildDemoSpriteElf(), "builtin_dmac_gif_demo.elf");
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

    // Load a standalone ELF or resolve SYSTEM.CNF/BOOT2 from an ISO/BIN image.
    // This loads the boot ELF for analysis/execution; it does NOT claim that the
    // disc is mounted as a complete guest-visible CDVD/FILEIO device.
    bool LoadElfOrDiscFromFile(const std::string& path) {
        std::ifstream probe(path, std::ios::binary);
        if (!probe) {
            SetError("DISC", "Cannot open selected file: " + path);
            return false;
        }
        std::array<u8, 4> magic{};
        probe.read(reinterpret_cast<char*>(magic.data()), static_cast<std::streamsize>(magic.size()));
        const bool is_elf = probe.gcount() == static_cast<std::streamsize>(magic.size()) &&
                            magic[0] == 0x7Fu && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F';
        probe.close();
        if (is_elf) return LoadElfFromFile(path);

        cdvd::Iso9660Extractor disc;
        const auto cnf = disc.ReadSystemCnf(path);
        if (!cnf.Ok()) {
            SetError("DISC", "Selected file is neither a readable ELF nor a supported PS2 ISO/BIN: " +
                              cnf.GetError().message);
            return false;
        }
        if (cnf.Value().boot2_path.empty()) {
            SetError("DISC", "SYSTEM.CNF does not contain a usable BOOT2 entry");
            return false;
        }
        const auto boot = disc.ExtractFile(path, cnf.Value().boot2_path);
        if (!boot.Ok()) {
            SetError("DISC", "BOOT2 extraction failed: " + boot.GetError().message);
            return false;
        }
        if (!LoadElfBuffer(boot.Value(), path + "!/" + cnf.Value().boot2_path)) return false;
        mounted_disc_path_ = path;
        mounted_boot_path_ = cnf.Value().boot2_path;
        std::string disc_err;
        if (disc_session_.Open(path, &disc_err)) {
            Log("DISC", "Opened persistent ISO9660 session (" +
                            std::to_string(disc_session_.EntryCount()) +
                            " entries) for " + mounted_boot_path_);
        } else {
            Log("DISC", "Warning: BOOT2 loaded but DiscSession failed to open: " + disc_err);
        }
        return true;
    }

    bool OpenDiscSession(const std::string& iso_path) {
        std::string disc_err;
        if (!disc_session_.Open(iso_path, &disc_err)) {
            Log("DISC", "OpenDiscSession failed: " + disc_err);
            return false;
        }
        mounted_disc_path_ = iso_path;
        Log("DISC", "Opened DiscSession (" + std::to_string(disc_session_.EntryCount()) +
                        " entries): " + iso_path);
        return true;
    }

    void CloseDiscSession() {
        disc_session_.Close();
        mounted_disc_path_.clear();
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
    bool StepFrame(std::size_t max_steps = 100000) {
        if (state_ != SessionState::Running) return false;
        perf_.BeginFrame();

        // Sync pad state into memory-mapped scratch address (0x01FFFE00) for homebrew polling
        ee_.Write16(0x01FFFE00u, pad_.ActiveLowMask());
        ee_.Write8(0x01FFFE02u, pad_.lx);
        ee_.Write8(0x01FFFE03u, pad_.ly);

        std::size_t steps = 0;
        bool ok = true;
        // Zero-alloc fixed direct-mapped hotspot table (sampled every 8th step for low overhead)
        std::array<u32, 64> slot_pc{};
        std::array<u32, 64> slot_hits{};
        std::size_t sampled = 0;
        while (steps < max_steps && state_ == SessionState::Running) {
            // Return from synthetic DMAC SIF0 IRQ handler cleanly
            if (in_dmac_irq_ && ee_.GetPc() == 0xFFFFFFF8u) {
                for (u8 r = 1; r < 32; ++r) {
                    ee_.SetGpr128(r, irq_saved_gprs_[r]);
                }
                ee_.ClearBranchState();
                ee_.SetPc(irq_saved_pc_);
                in_dmac_irq_ = false;
                if (last_sif0_sub_addr_ != 0u) {
                    last_sif0_post_psize_ = ee_.Read32(last_sif0_sub_addr_);
                }
                ++sif0_irq_returned_;
                Log("SIF", "SIF0 DMAC IRQ returned to PC=0x" + ToHex(irq_saved_pc_) +
                               " (pkt_psize_after=0x" + ToHex(last_sif0_post_psize_) + ")");
            }
            // Dispatch genuine IOP->EE SIF_CMD_SET_SREG (reg=0, val=1) via registered DMAC ch=5 handler
            if (!in_dmac_irq_ && !ee_.IsBranchPending() && syscalls_.ConsumePendingSif0InitReply()) {
                const u32 sub_addr = syscalls_.SifReg(0x80000001u);
                const EeIntcHandlerEntry* ch5 = nullptr;
                for (const auto& [hid, h] : syscalls_.DmacHandlers()) {
                    if (h.cause == 5u && h.handler != 0u && (h.handler & 3u) == 0u) {
                        ch5 = &h;
                        break;
                    }
                }
                if (ch5 != nullptr && sub_addr != 0u &&
                    (sub_addr & 0x01FFFFFFu) + 8u <= EeSyscallDispatcher::kDefaultEeRamSize) {
                    // SIF_REG_SUBADDR points to the cmd_data struct whose first word is pkt_addr!
                    const u32 pkt_addr = ee_.Read32(sub_addr);
                    const u32 target_pkt = (pkt_addr != 0u && (pkt_addr & 3u) == 0u &&
                                            (pkt_addr & 0x01FFFFFFu) + 32u <= EeSyscallDispatcher::kDefaultEeRamSize)
                                               ? pkt_addr
                                               : sub_addr;
                    // Standard PS2 SifCmdSRegData packet written to *SUBADDR (pkt_addr)
                    ee_.Write32(target_pkt + 0x00u, 24u);          // psize
                    ee_.Write32(target_pkt + 0x04u, 0u);           // dsize
                    ee_.Write32(target_pkt + 0x08u, 0x80000001u);  // SIF_CMD_SET_SREG
                    ee_.Write32(target_pkt + 0x0Cu, 0u);           // opt
                    ee_.Write32(target_pkt + 0x10u, 0u);           // sreg index 0
                    ee_.Write32(target_pkt + 0x14u, 1u);           // sreg value 1
                    for (u8 r = 1; r < 32; ++r) {
                        irq_saved_gprs_[r] = ee_.GetGpr128(r);
                    }
                    irq_saved_pc_ = ee_.GetPc();
                    in_dmac_irq_ = true;
                    last_sif0_sub_addr_ = target_pkt;
                    ++sif0_irq_dispatched_;
                    ee_.SetGprU32(4, 5u);         // a0 = channel 5 (SIF0)
                    ee_.SetGprU32(5, ch5->arg);   // a1 = handler arg
                    ee_.SetGprU32(31, 0xFFFFFFF8u);  // sentinel return PC
                    ee_.SetPc(ch5->handler);
                    Log("SIF", "Dispatching SIF0 DMAC ch=5@0x" + ToHex(ch5->handler) +
                                   " (SUB=0x" + ToHex(sub_addr) + ", pkt=0x" + ToHex(target_pkt) +
                                   ", arg=0x" + ToHex(ch5->arg) + ")");
                }
            }
            // Accept EE interrupts only at architectural instruction boundaries.
            // If a branch has scheduled its delay slot, defer interrupt entry until
            // that slot has executed and the branch target becomes the next PC.
            if (!ee_.IsBranchPending() && ee_.TryAcceptInterrupt()) {
                Log("INTC", "Accepted EE interrupt; exception vector PC=0x" + ToHex(ee_.GetPc()) +
                                " EPC=0x" + ToHex(ee_.GetCop0(14u)));
            }

            const u32 pc = ee_.GetPc();
            if ((pc & 3u) != 0u) {
                SetError("ERROR", "Unaligned PC=0x" + ToHex(pc) +
                                      " (from branch PC=0x" + ToHex(last_branch_pc_) +
                                      " '" + mips::R5900Decoder::Disassemble(last_branch_pc_, last_branch_raw_) + "'" +
                                      ", ra=0x" + ToHex(ee_.GetGprU32(31)) +
                                      ", sp=0x" + ToHex(ee_.GetGprU32(29)) +
                                      ", v0=0x" + ToHex(ee_.GetGprU32(2)) +
                                      ", v1=0x" + ToHex(ee_.GetGprU32(3)) + ")");
                state_ = SessionState::Error;
                perf_.EndSession();
                ok = false;
                break;
            }
            if (pc == 0xFFFFFFFCu) {
                Log("RUNTIME", "Program returned cleanly to sentinel RA after " +
                                   std::to_string(instructions_executed_) + " insns");
                state_ = SessionState::Stopped;
                perf_.EndSession();
                ok = false;
                break;
            }
            const u32 raw = ee_.Read32(pc);
            const bool was_branch_pending = ee_.IsBranchPending();
            const GuestAddress pending_target = ee_.GetBranchTarget();

            if (!ee_.StepInterpreter(pc, raw)) {
                const auto d = mips::R5900Decoder::Decode(pc, raw);
                if (!d.is_supported) {
                    SetError("ERROR", "Unsupported R5900 instruction at PC=0x" + ToHex(pc) +
                                          " raw=0x" + ToHex(raw) + " (" + d.note + ")");
                } else {
                    SetError("ERROR", "Runtime trap executing PC=0x" + ToHex(pc) + " raw=0x" + ToHex(raw));
                }
                state_ = SessionState::Error;
                perf_.EndSession();
                ok = false;
                break;
            }

            if ((steps & 7u) == 0u) {
                const std::size_t idx = (pc >> 2) & 63u;
                if (slot_pc[idx] == pc || slot_hits[idx] == 0u) {
                    slot_pc[idx] = pc;
                    ++slot_hits[idx];
                } else if (slot_hits[idx] > 0u) {
                    --slot_hits[idx];
                }
                ++sampled;
            }
            ++steps;
            ++instructions_executed_;
            timers_.Tick(1);

            if (state_ != SessionState::Running) {
                ok = false;
                break;
            }

            if (was_branch_pending) {
                last_branch_pc_ = pc - 4u;
                last_branch_raw_ = ee_.Read32(last_branch_pc_);
                ee_.ClearBranchState();
                ee_.SetPc(pending_target);
            } else {
                ee_.SetPc(pc + 4u);
            }
        }

        last_frame_steps_ = steps;
        hotspot_pc_ = 0;
        hotspot_raw_ = 0;
        hotspot_hits_ = 0;
        for (std::size_t i = 0; i < 64u; ++i) {
            if (slot_hits[i] > hotspot_hits_) {
                hotspot_hits_ = slot_hits[i];
                hotspot_pc_ = slot_pc[i];
            }
        }
        // Scale sampled hits back to total step count estimate
        if (sampled > 0u && steps > 0u) {
            hotspot_hits_ = static_cast<u32>((static_cast<u64>(hotspot_hits_) * steps) / sampled);
        }
        if (hotspot_hits_ > 0u) {
            hotspot_raw_ = ee_.Read32(hotspot_pc_);
        }

        // Raise VBlank INTC bit at frame boundary
        intc_.Raise(1u << 2);
        RefreshIntcCop0Line();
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
        oss << "=== Homebrew Lab Status (v0.19.3) ===\n"
            << "State:                " << StateName() << "\n"
            << "Loaded ELF:           " << (elf_loaded_ ? loaded_name_ : "(none)") << "\n"
            << "Disc Image:           " << (mounted_disc_path_.empty() ? "(not mounted)" : mounted_disc_path_) << "\n"
            << "BOOT2:                " << (mounted_boot_path_.empty() ? "(standalone ELF)" : mounted_boot_path_) << "\n"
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
            << "SPU2 Frames Mixed:    " << spu2_.frames_mixed << "\n"
            << "MMIO Writes (DMA/GS): " << dmac_writes_ << " / " << gs_writes_ << "\n"
            << "EE Syscalls (OK/Miss):" << syscalls_.HandledCount() << " / " << syscalls_.UnhandledCount() << " (last=" << syscalls_.LastSyscallName();
        if (std::string(syscalls_.LastSyscallName()) == "SifGetReg") {
            oss << "[0x" << ToHex(syscalls_.LastSifGetReg()) << "]";
        }
        oss << ")\n";
        if (hotspot_hits_ > 0u) {
            oss << "Hotspot PC:           0x" << ToHex(hotspot_pc_)
                << " (hits=" << hotspot_hits_ << "/" << last_frame_steps_
                << ", raw=0x" << ToHex(hotspot_raw_) << ")\n";
            if ((state_ == SessionState::Running || state_ == SessionState::Paused) && last_frame_steps_ >= 16u &&
                (hotspot_hits_ * 5u >= last_frame_steps_ || (hotspot_hits_ >= 1000u && last_frame_steps_ >= 10000u))) {
                oss << "Stall Hint:           Likely wait/poll loop around 0x" << ToHex(hotspot_pc_) << "\n";
                const u32 r_a0 = ee_.GetGprU32(4);
                const u32 r_a1 = ee_.GetGprU32(5);
                oss << "Hotspot Regs:         "
                    << "v0=0x" << ToHex(ee_.GetGprU32(2))
                    << " v1=0x" << ToHex(ee_.GetGprU32(3))
                    << " a0=0x" << ToHex(r_a0)
                    << " a1=0x" << ToHex(r_a1)
                    << " a2=0x" << ToHex(ee_.GetGprU32(6))
                    << " s0=0x" << ToHex(ee_.GetGprU32(16))
                    << " ra=0x" << ToHex(ee_.GetGprU32(31)) << "\n";
                auto peek_str = [&](u32 addr) -> std::string {
                    const u32 phys = addr & 0x01FFFFFFu;
                    if (addr == 0u || phys + 24u > 32u * 1024u * 1024u) return "(n/a)";
                    std::string s;
                    s.reserve(24);
                    for (u32 i = 0; i < 24u; ++i) {
                        const u8 b = ee_.Read8(addr + i);
                        s.push_back((b >= 0x20u && b <= 0x7Eu) ? static_cast<char>(b) : '.');
                    }
                    return s;
                };
                oss << "Hotspot Args:         "
                    << "a0=\"" << peek_str(r_a0) << "\" "
                    << "a1=\"" << peek_str(r_a1) << "\"\n";
                oss << "Hotspot Window:\n";
                const GuestAddress start_pc = (hotspot_pc_ >= 12u) ? (hotspot_pc_ - 12u) : 0u;
                for (u32 i = 0; i < 8u; ++i) {
                    const GuestAddress addr = start_pc + i * 4u;
                    const u32 word = ee_.Read32(addr);
                    oss << ((addr == hotspot_pc_) ? "  > 0x" : "    0x")
                        << ToHex(addr) << ": "
                        << mips::R5900Decoder::Disassemble(addr, word) << "\n";
                }
                const GuestAddress ra_val = ee_.GetGprU32(31);
                if (ra_val >= 16u && (ra_val & 3u) == 0u && ra_val != 0xFFFFFFFCu) {
                    oss << "Caller Window (ra=0x" << ToHex(ra_val) << "):\n";
                    for (u32 i = 0; i < 7u; ++i) {
                        const GuestAddress addr = (ra_val - 12u) + i * 4u;
                        const u32 word = ee_.Read32(addr);
                        oss << ((addr == ra_val) ? "  > 0x" : "    0x")
                            << ToHex(addr) << ": "
                            << mips::R5900Decoder::Disassemble(addr, word) << "\n";
                    }
                }
                const GuestAddress cur_pc = ee_.GetPc();
                if (cur_pc >= 28u && (cur_pc & 3u) == 0u && cur_pc != hotspot_pc_) {
                    oss << "Current PC Window (0x" << ToHex(cur_pc) << "):\n";
                    for (u32 i = 0; i < 16u; ++i) {
                        const GuestAddress addr = (cur_pc - 24u) + i * 4u;
                        const u32 word = ee_.Read32(addr);
                        oss << ((addr == cur_pc) ? "  > 0x" : "    0x")
                            << ToHex(addr) << ": "
                            << mips::R5900Decoder::Disassemble(addr, word) << "\n";
                    }
                }
            }
        }
        if (!syscalls_.LastUnhandledSummary().empty()) {
            oss << "Last Missed Syscall:  " << syscalls_.LastUnhandledSummary() << "\n";
        }
        if (sif0_irq_dispatched_ > 0u || sif0_irq_returned_ > 0u) {
            oss << "SIF0 IRQ (Run/Ret):   " << sif0_irq_dispatched_ << " / " << sif0_irq_returned_
                << " (pkt=0x" << ToHex(last_sif0_sub_addr_)
                << ", psize=0x" << ToHex(last_sif0_post_psize_) << ")\n";
        }
        if (!syscalls_.DmacHandlers().empty()) {
            oss << "DMAC Handlers:        ";
            bool first = true;
            for (const auto& [hid, h] : syscalls_.DmacHandlers()) {
                if (!first) oss << ", ";
                first = false;
                oss << "ch=" << h.cause << "@0x" << ToHex(h.handler) << "(arg=0x" << ToHex(h.arg) << ")";
            }
            oss << "\n";
        }
        if (syscalls_.IopRpc().LoadedModuleCount() > 0u || disc_session_.IsOpen()) {
            oss << "Disc / IRX Modules:   iso_open=" << (disc_session_.IsOpen() ? "YES" : "NO")
                << " entries=" << disc_session_.EntryCount()
                << " reads=" << disc_session_.ReadCount()
                << " irx_loaded=" << syscalls_.IopRpc().LoadedModuleCount() << "\n";
            if (!disc_session_.LastReadPath().empty()) {
                oss << "Last Disc Read:       " << disc_session_.LastReadPath() << "\n";
            }
        }
        oss << "LOADFILE (Req/OK/Fail): " << syscalls_.IopRpc().LoadFileRequestCount()
            << " / " << syscalls_.IopRpc().LoadFileSuccessCount()
            << " / " << syscalls_.IopRpc().LoadFileFailureCount() << "\n";
        if (!syscalls_.IopRpc().LastLoadFilePath().empty()) {
            oss << "LOADFILE Path:        " << syscalls_.IopRpc().LastLoadFilePath() << "\n";
        }
        if (!syscalls_.IopRpc().LastLoadFileError().empty()) {
            oss << "LOADFILE Error:       " << syscalls_.IopRpc().LastLoadFileError() << "\n";
        }
                if (syscalls_.IopRpc().BindCount() > 0u || syscalls_.IopRpc().CallCount() > 0u) {
            oss << "IOP RPC (Bind/Call):  " << syscalls_.IopRpc().BindCount()
                << " / " << syscalls_.IopRpc().CallCount();
            if (!syscalls_.IopRpc().LastSummary().empty()) {
                oss << " (" << syscalls_.IopRpc().LastSummary() << ")";
            }
            oss << "\n";
        }
        if (last_sif0_post_psize_ != 0u) {
            for (const auto& [hid, h] : syscalls_.DmacHandlers()) {
                if (h.cause == 5u && h.handler != 0u && (h.handler & 3u) == 0u) {
                    oss << "SIF0 Handler Window (0x" << ToHex(h.handler) << "):\n";
                    for (u32 i = 0; i < 12u; ++i) {
                        const GuestAddress addr = h.handler + i * 4u;
                        const u32 word = ee_.Read32(addr);
                        oss << "    0x" << ToHex(addr) << ": "
                            << mips::R5900Decoder::Disassemble(addr, word) << "\n";
                    }
                    break;
                }
            }
        }
        oss << "SIF Regs:             SMFLG=0x" << ToHex(syscalls_.SifReg(0x4u))
            << " MAIN=0x" << ToHex(syscalls_.SifReg(0x80000000u))
            << " SUB=0x" << ToHex(syscalls_.SifReg(0x80000001u))
            << " MSCOM=0x" << ToHex(syscalls_.SifReg(0x80000002u)) << "\n";
        if (!syscalls_.LastSifDmaSummary().empty()) {
            oss << "Last SifSetDma:       " << syscalls_.LastSifDmaSummary() << "\n";
        }
        if (!recent_syscalls_.empty()) {
            oss << "Recent Syscalls (5):  ";
            for (std::size_t i = 0; i < recent_syscalls_.size(); ++i) {
                if (i > 0u) oss << " -> ";
                oss << recent_syscalls_[i];
            }
            oss << "\n";
        }
        if (!last_error_.empty()) {
            oss << "Last Error:           " << last_error_ << "\n";
        }
        return oss.str();
    }

    // Explicit developer operation for validating an IRX/IOP ELF extracted from
    // the currently selected disc. This maps PT_LOAD segments into IOP RAM only;
    // module relocation and IRX start/stop execution are intentionally not implied.
    bool LoadIopModuleFromDisc(const std::string& entry_path) {
        if (mounted_disc_path_.empty()) {
            SetError("IOP", "No ISO/BIN image is selected; load a disc before loading an IOP module");
            return false;
        }
        cdvd::Iso9660Extractor disc;
        const auto image = disc.ExtractFile(mounted_disc_path_, entry_path);
        if (!image.Ok()) {
            SetError("IOP", "Cannot extract IOP module " + entry_path + ": " + image.GetError().message);
            return false;
        }
        iop::IopModuleInfo info;
        std::string error;
        if (!iop_.LoadElfModule(entry_path, image.Value(), &info, &error)) {
            SetError("IOP", "Cannot map IOP ELF " + entry_path + ": " + error);
            return false;
        }
        Log("IOP", "Mapped IOP ELF " + entry_path + " at 0x" + ToHex(info.load_addr) +
                    " (" + std::to_string(info.size) + " bytes, entry=0x" + ToHex(info.entry_point) +
                    "; relocation and IRX init are not executed)");
        return true;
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
    [[nodiscard]] const EeSyscallDispatcher& Syscalls() const noexcept { return syscalls_; }
    [[nodiscard]] EeSyscallDispatcher& Syscalls() noexcept { return syscalls_; }
    [[nodiscard]] u64 DmacWrites() const noexcept { return dmac_writes_; }
    [[nodiscard]] u64 GsWrites() const noexcept { return gs_writes_; }
    [[nodiscard]] u32 HotspotPc() const noexcept { return hotspot_pc_; }
    [[nodiscard]] u32 HotspotHits() const noexcept { return hotspot_hits_; }
    [[nodiscard]] const std::deque<std::string>& RecentSyscalls() const noexcept { return recent_syscalls_; }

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
    EeSyscallDispatcher syscalls_;
    RealPerfMonitor perf_;
    std::deque<DebugLogEntry> logs_;
    std::vector<u8> cached_elf_;
    std::string loaded_name_;
    std::string mounted_disc_path_;
    std::string mounted_boot_path_;
    std::string last_error_;
    u32 entry_point_ = 0;
    std::size_t loaded_segments_ = 0;
    std::size_t loaded_bytes_ = 0;
    u64 instructions_executed_ = 0;
    u64 frames_executed_ = 0;
    u64 dmac_writes_ = 0;
    u64 gs_writes_ = 0;
    u32 hotspot_pc_ = 0;
    bool in_dmac_irq_ = false;
    GuestAddress irq_saved_pc_ = 0;
    std::array<ee::Reg128, 32> irq_saved_gprs_{};
    u32 sif0_irq_dispatched_ = 0;
    u32 sif0_irq_returned_ = 0;
    u32 last_sif0_sub_addr_ = 0;
    u32 last_sif0_post_psize_ = 0;
    DiscSession disc_session_;
    iop::IrxLoader irx_loader_;
    u32 hotspot_raw_ = 0;
    u32 hotspot_hits_ = 0;
    GuestAddress last_branch_pc_ = 0;
    u32 last_branch_raw_ = 0;
    std::size_t last_frame_steps_ = 0;
    std::deque<std::string> recent_syscalls_;
    bool elf_loaded_ = false;
};

}  // namespace ps2sdk::homelab
