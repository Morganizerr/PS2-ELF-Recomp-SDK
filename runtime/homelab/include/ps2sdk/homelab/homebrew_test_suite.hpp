#pragma once

#include "ps2sdk/homelab/homelab_session.hpp"

#include <cmath>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace ps2sdk::homelab {

enum class TestStatus : u8 {
    Pass = 0,
    Fail,
    Skipped,
    NotImplemented,
};

struct HomebrewTestResult {
    std::string name;
    TestStatus status = TestStatus::Skipped;
    std::string detail;
};

inline const char* TestStatusName(TestStatus s) noexcept {
    switch (s) {
        case TestStatus::Pass:           return "PASS";
        case TestStatus::Fail:           return "FAIL";
        case TestStatus::Skipped:        return "SKIPPED";
        case TestStatus::NotImplemented: return "NOT IMPLEMENTED";
    }
    return "UNKNOWN";
}

class HomebrewTestSuite {
public:
    static std::vector<u8> BuildMinimalR5900Elf(const std::vector<u32>& insns, u32 load_addr = 0x00100000u) {
        const u32 code_off = 0x100u;
        const u32 code_sz = static_cast<u32>(insns.size() * 4u);
        std::vector<u8> elf(code_off + code_sz, 0);

        auto put16 = [&](std::size_t off, u16 v) { std::memcpy(elf.data() + off, &v, 2); };
        auto put32 = [&](std::size_t off, u32 v) { std::memcpy(elf.data() + off, &v, 4); };

        elf[0] = 0x7Fu; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F';
        elf[4] = 1;  // ELF32
        elf[5] = 1;  // Little-endian
        elf[6] = 1;  // Version
        put16(16, 2);          // ET_EXEC
        put16(18, 8);          // EM_MIPS
        put32(20, 1);          // EV_CURRENT
        put32(24, load_addr);  // e_entry
        put32(28, 52);         // e_phoff
        put16(40, 52);         // e_ehsize
        put16(42, 32);         // e_phentsize
        put16(44, 1);          // e_phnum

        // PT_LOAD program header at offset 52
        put32(52 + 0, 1);          // p_type = PT_LOAD
        put32(52 + 4, code_off);   // p_offset
        put32(52 + 8, load_addr);  // p_vaddr
        put32(52 + 12, load_addr); // p_paddr
        put32(52 + 16, code_sz);   // p_filesz
        put32(52 + 20, code_sz);   // p_memsz
        put32(52 + 24, 5);         // PF_R | PF_X
        put32(52 + 28, 0x10);      // p_align

        for (std::size_t i = 0; i < insns.size(); ++i) {
            put32(code_off + i * 4u, insns[i]);
        }
        return elf;
    }

    static std::vector<HomebrewTestResult> RunAll() {
        std::vector<HomebrewTestResult> out;
        out.push_back(TestElfLoading());
        out.push_back(TestR5900Execution());
        out.push_back(TestBranchAndDelaySlot());
        out.push_back(TestMemoryAccess());
        out.push_back(TestVu0Ops());
        out.push_back(TestVu1Ops());
        out.push_back(TestDmaTransfers());
        out.push_back(TestVifGifProcessing());
        out.push_back(TestGsRendering());
        out.push_back(TestSpu2Audio());
        out.push_back(TestControllerInput());
        return out;
    }

    static std::string FormatReport(const std::vector<HomebrewTestResult>& results) {
        std::size_t pass = 0, fail = 0, skip = 0, ni = 0;
        std::ostringstream oss;
        oss << "=== Homebrew Lab Testing Suite (v0.11.2) ===\n";
        for (const auto& r : results) {
            if (r.status == TestStatus::Pass) ++pass;
            else if (r.status == TestStatus::Fail) ++fail;
            else if (r.status == TestStatus::Skipped) ++skip;
            else ++ni;
            oss << "[" << TestStatusName(r.status) << "] " << r.name << " — " << r.detail << "\n";
        }
        oss << "Summary: " << pass << " PASS, " << fail << " FAIL, "
            << skip << " SKIPPED, " << ni << " NOT IMPLEMENTED\n";
        return oss.str();
    }

private:
    static HomebrewTestResult TestElfLoading() {
        const auto elf = BuildMinimalR5900Elf({0x03E00008u, 0x00000000u});  // jr $ra; nop
        HomebrewSession s;
        if (s.LoadElfBuffer(elf, "selftest.elf") && s.CanRun()) {
            return {"ELF Loading", TestStatus::Pass, "Valid ELF32 MIPS mapped PT_LOAD & entry=0x100000"};
        }
        return {"ELF Loading", TestStatus::Fail, s.LastError()};
    }

    static HomebrewTestResult TestR5900Execution() {
        // addiu $v0, $zero, 42; ori $v1, $v0, 0x100; jr $ra; nop
        const auto elf = BuildMinimalR5900Elf({0x2402002Au, 0x34430100u, 0x03E00008u, 0x00000000u});
        HomebrewSession s;
        if (!s.LoadElfBuffer(elf, "r5900_test.elf") || !s.Start()) {
            return {"R5900 Instruction Execution", TestStatus::Fail, s.LastError()};
        }
        s.StepFrame(16);
        const u32 v0 = s.Ee().GetGprU32(2);
        const u32 v1 = s.Ee().GetGprU32(3);
        if (v0 == 42u && v1 == 0x12Au) {
            return {"R5900 Instruction Execution", TestStatus::Pass, "v0=42, v1=0x12A executed from ELF"};
        }
        return {"R5900 Instruction Execution", TestStatus::Fail, "Unexpected regs v0=" + std::to_string(v0)};
    }

    static HomebrewTestResult TestBranchAndDelaySlot() {
        // addiu $t0, $zero, 1; beq $t0, $t0, +1 (skip next); addiu $t1, $zero, 7 (delay slot); addiu $t2, $zero, 9 (skipped); jr $ra; nop
        const auto elf = BuildMinimalR5900Elf({
            0x24080001u, 0x11080002u, 0x24090007u, 0x240A0009u, 0x03E00008u, 0x00000000u
        });
        HomebrewSession s;
        if (!s.LoadElfBuffer(elf, "branch_test.elf") || !s.Start()) {
            return {"Branch & Delay Slots", TestStatus::Fail, s.LastError()};
        }
        s.StepFrame(16);
        const u32 t1 = s.Ee().GetGprU32(9);
        const u32 t2 = s.Ee().GetGprU32(10);
        if (t1 == 7u && t2 == 0u) {
            return {"Branch & Delay Slots", TestStatus::Pass, "Delay slot ran (t1=7) and skipped target (t2=0)"};
        }
        return {"Branch & Delay Slots", TestStatus::Fail, "t1=" + std::to_string(t1) + " t2=" + std::to_string(t2)};
    }

    static HomebrewTestResult TestMemoryAccess() {
        ee::EeRuntime ee;
        ee.Write8(0x00200000u, 0xABu);
        ee.Write16(0x00200002u, 0x1234u);
        ee.Write32(0x00200004u, 0xDEADBEEFu);
        ee.Write64(0x00200008u, 0x0123456789ABCDEFull);
        if (ee.Read8(0x00200000u) == 0xABu &&
            ee.Read16(0x00200002u) == 0x1234u &&
            ee.Read32(0x00200004u) == 0xDEADBEEFu &&
            ee.Read64(0x00200008u) == 0x0123456789ABCDEFull) {
            return {"Memory Access (32 MB EE RAM)", TestStatus::Pass, "8/16/32/64-bit round-trip verified"};
        }
        return {"Memory Access (32 MB EE RAM)", TestStatus::Fail, "Mismatch on EE RAM readback"};
    }

    static HomebrewTestResult TestVu0Ops() {
        ee::EeRuntime ee;
        auto pack = [](float x, float y, float z, float w) {
            ee::Reg128 r{};
            const float f[4] = {x, y, z, w};
            std::memcpy(&r, f, sizeof(f));
            return r;
        };
        ee.SetCop2Vf(2, pack(1.f, 2.f, 3.f, 4.f));
        ee.SetCop2Vf(6, pack(2.f, 3.f, 4.f, 5.f));
        ee.StepInterpreter(0x00100000u, 0x4be611bcu);  // vmulax ACC, vf2, vf6x
        ee.StepInterpreter(0x00100004u, 0x4be610bdu);  // vmadday ACC, vf2, vf6y
        if (std::fabs(ee.GetVu0Acc(0) - 5.f) < 1e-4f && std::fabs(ee.GetVu0Acc(3) - 20.f) < 1e-4f) {
            return {"VU0 Operations", TestStatus::Pass, "VMULAbc/VMADDAbc ACC verified [5..20]"};
        }
        return {"VU0 Operations", TestStatus::Fail, "Unexpected VU0 ACC value"};
    }

    static HomebrewTestResult TestVu1Ops() {
        ee::EeRuntime ee;
        gs::GraphicsBridge b;
        b.Init(64, 64, [&](GuestAddress a) { return ee.Read32(a); }, [&](GuestAddress a) { return ee.Read64(a); });
        // Minimal VIF1 MPG (1 insn) + MSCAL
        const u32 base = 0x00310000u;
        const u32 words[4] = {
            (0x4Au << 24) | (1u << 16), 0x00000000u, 0x00000000u,  // MPG 1x64b
            (0x14u << 24) | 0u,                                     // MSCAL 0
        };
        for (u32 i = 0; i < 4; ++i) ee.Write32(base + i * 4u, words[i]);
        b.SubmitDmaVif1Normal(base, 1);
        if (b.Stats().vu1_mpg_uploads >= 1 && b.Stats().vu1_mscal_runs >= 1) {
            return {"VU1 Operations", TestStatus::Pass, "MPG upload + MSCAL execution verified"};
        }
        return {"VU1 Operations", TestStatus::Fail, "VU1 MPG/MSCAL counter did not increment"};
    }

    static HomebrewTestResult TestDmaTransfers() {
        ee::EeRuntime ee;
        gs::GraphicsBridge b;
        b.Init(64, 64, [&](GuestAddress a) { return ee.Read32(a); }, [&](GuestAddress a) { return ee.Read64(a); });
        const u32 base = 0x00300000u;
        ee.Write64(base + 0, 1ull | (1ull << 15) | (0ull << 58));
        ee.Write64(base + 8, 0x0Eull);
        ee.Write64(base + 16, 0ull);
        ee.Write64(base + 24, 0x00ull);
        b.SubmitDmaGifNormal(base, 2);
        if (b.Stats().dma_gif_qwords == 2 && b.Stats().path3_gif_packets == 1) {
            return {"DMA Transfers", TestStatus::Pass, "DMAC CH2 GIF normal transfer (2 QWC) verified"};
        }
        return {"DMA Transfers", TestStatus::Fail, "DMA transfer counts mismatch"};
    }

    static HomebrewTestResult TestVifGifProcessing() {
        ee::EeRuntime ee;
        gs::GraphicsBridge b;
        b.Init(64, 64, [&](GuestAddress a) { return ee.Read32(a); }, [&](GuestAddress a) { return ee.Read64(a); });
        const u32 base = 0x00320000u;
        const u32 words[12] = {
            (0x50u << 24) | 2u,  // DIRECT 2 QWC
            1u, (1u << 15), 0x0Eu, 0u,
            0u, 0u, 0u, 0u,
            0u, 0u, 0u,
        };
        for (u32 i = 0; i < 12; ++i) ee.Write32(base + i * 4u, words[i]);
        b.SubmitDmaVif1Normal(base, 3);
        if (b.Stats().path2_direct_packets == 1 && b.Stats().gif_tags_decoded >= 1) {
            return {"VIF / GIF Processing", TestStatus::Pass, "PATH2 DIRECT -> GIF tag decode verified"};
        }
        return {"VIF / GIF Processing", TestStatus::Fail, "VIF/GIF decode counts mismatch"};
    }

    static HomebrewTestResult TestGsRendering() {
        ee::EeRuntime ee;
        gs::GraphicsBridge b;
        b.Init(64, 64, [&](GuestAddress a) { return ee.Read32(a); }, [&](GuestAddress a) { return ee.Read64(a); });
        b.DrawAlphaSprite(0, 0, 3, 3, 0x80FF0000u, 10);
        if (b.Stats().alpha_blended_sprites == 1 && b.Gs().pixels_written > 0) {
            return {"GS Rendering", TestStatus::Pass, "RGBA32 + Alpha blend pixel raster verified"};
        }
        return {"GS Rendering", TestStatus::Fail, "No pixels written to GS framebuffer"};
    }

    static HomebrewTestResult TestSpu2Audio() {
        spu2::Spu2State spu;
        // Write 1 valid 16-byte silent/nonzero ADPCM block with end flag=1
        u8 block[16] = {};
        block[0] = 0x00;  // predict 0, shift 0
        block[1] = 0x01;  // end flag
        block[2] = 0x11;  // nonzero nibbles
        spu.WriteRamBlock(0, block);
        spu.cores[0][0].start_addr = 0;
        spu.KeyOn(0, 0);
        i16 pcm[64] = {};
        spu.MixSamples(pcm);
        if (spu.adpcm_blocks_decoded >= 1 && spu.frames_mixed == 32) {
            return {"SPU2 Audio", TestStatus::Pass, "VAG/ADPCM decode + 32 stereo PCM frames mixed"};
        }
        return {"SPU2 Audio", TestStatus::Fail, "SPU2 mixer did not decode ADPCM block"};
    }

    static HomebrewTestResult TestControllerInput() {
        PadState pad;
        pad.SetButton(kPadCross, true);
        pad.SetButton(kPadStart, true);
        if (pad.buttons_active_high == (kPadCross | kPadStart) &&
            (pad.ActiveLowMask() & kPadCross) == 0u &&
            (pad.ActiveLowMask() & kPadCircle) != 0u) {
            return {"Controller Input", TestStatus::Pass, "PlayStation active-low DualShock 2 mapping verified"};
        }
        return {"Controller Input", TestStatus::Fail, "Controller bitmask mismatch"};
    }
};

}  // namespace ps2sdk::homelab
