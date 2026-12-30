#include "ps2sdk/analysis/sce_symbols.hpp"
#include "ps2sdk/gs/gs_swizzled_vram.hpp"
#include "ps2sdk/homelab/ee_syscalls.hpp"
#include "ps2sdk/homelab/homelab_session.hpp"

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

using namespace ps2sdk;

void TestSyscallsViaRealElf() {
    homelab::HomebrewSession session;

    // Build a tiny real ELF32 calling PS2 EE syscalls:
    //   $v1 = 0x7F (GetMemorySize) -> $s0 = $v0 (32 MB)
    //   $v1 = 0x79 (SifSetReg), $a0 = 0x80000000, $a1 = 0x1234
    //   $v1 = 0x7A (SifGetReg), $a0 = 0x80000000 -> $s1 = $v0 (0x1234)
    //   $v1 = 0x14 (EnableIntc), $a0 = 2 (VBlank)
    //   $v1 = 0x71 (GsPutIMR), $a0 = 0x0000AA55
    //   $v1 = 0xEE (unimplemented) -> recorded honestly in UnhandledCount()
    //   $v1 = 0x04 (Exit), $a0 = 0 -> stops cleanly
    std::vector<u32> code;
    auto lui = [&](u8 rt, u16 imm) { code.push_back((0x0Fu << 26) | (u32(rt) << 16) | imm); };
    auto ori = [&](u8 rt, u8 rs, u16 imm) { code.push_back((0x0Du << 26) | (u32(rs) << 21) | (u32(rt) << 16) | imm); };
    auto addiu = [&](u8 rt, u8 rs, i16 imm) { code.push_back((0x09u << 26) | (u32(rs) << 21) | (u32(rt) << 16) | u16(imm)); };
    auto or_reg = [&](u8 rd, u8 rs, u8 rt) { code.push_back((u32(rs) << 21) | (u32(rt) << 16) | (u32(rd) << 11) | 0x25u); };
    auto syscall = [&]() { code.push_back(0x0000000Cu); };

    // GetMemorySize -> $s0 ($16)
    addiu(3, 0, 0x7F);
    syscall();
    or_reg(16, 2, 0);

    // SifSetReg(0x80000000, 0x1234)
    lui(4, 0x8000);
    addiu(5, 0, 0x1234);
    addiu(3, 0, 0x79);
    syscall();

    // SifGetReg(0x80000000) -> $s1 ($17)
    lui(4, 0x8000);
    addiu(3, 0, 0x7A);
    syscall();
    or_reg(17, 2, 0);

    // EnableIntc(2)
    addiu(4, 0, 2);
    addiu(3, 0, 0x14);
    syscall();

    // GsPutIMR(0xAA55)
    ori(4, 0, 0xAA55);
    addiu(3, 0, 0x71);
    syscall();

    // Unknown syscall 0xEE (must increment UnhandledCount honestly)
    addiu(3, 0, 0xEE);
    syscall();

    // Exit(0)
    addiu(4, 0, 0);
    addiu(3, 0, 0x04);
    syscall();

    // Build minimal ELF32 LE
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

    assert(session.LoadElfBuffer(elf, "syscall_test.elf"));
    assert(session.Start());
    const bool keep_running = session.StepFrame(1000);
    assert(!keep_running);
    assert(session.State() == homelab::SessionState::Stopped);
    assert(session.Syscalls().HasExited());
    assert(session.Syscalls().LastExitCode() == 0);
    assert(session.Ee().GetGprU32(16) == 32u * 1024u * 1024u);
    assert(session.Ee().GetGprU32(17) == 0x1234u);
    assert(session.Syscalls().IntcMask() == (1u << 2));
    assert(session.Syscalls().GsImr() == 0x0000AA55u);
    assert(session.Syscalls().HandledCount() == 6u);
    assert(session.Syscalls().UnhandledCount() == 1u);
    std::cout << "[PASS] EE Kernel SYSCALL dispatcher (6 handled, 1 honest unhandled, Exit halted)\n";
}

void TestSwizzledGsVram() {
    gs::GsSwizzledVram vram;
    assert(vram.SizeBytes() == 4u * 1024u * 1024u);

    // PSMCT32 64x32 page round-trip
    for (u32 y = 0; y < 32; ++y) {
        for (u32 x = 0; x < 64; ++x) {
            const u32 c = 0xFF000000u | (x << 8) | y;
            vram.WritePSMCT32(0, 1, x, y, c);
        }
    }
    for (u32 y = 0; y < 32; ++y) {
        for (u32 x = 0; x < 64; ++x) {
            assert(vram.ReadPSMCT32(0, 1, x, y) == (0xFF000000u | (x << 8) | y));
        }
    }

    // PSMCT16 round-trip
    vram.Clear();
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            vram.WritePSMCT16(0, 1, x, y, static_cast<u16>((y << 8) | x));
        }
    }
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            assert(vram.ReadPSMCT16(0, 1, x, y) == static_cast<u16>((y << 8) | x));
        }
    }

    // PSMT8 round-trip
    vram.Clear();
    for (u32 y = 0; y < 32; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            vram.WritePSMT8(0, 2, x, y, static_cast<u8>((x * 3 + y * 5) & 0xFFu));
        }
    }
    for (u32 y = 0; y < 32; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            assert(vram.ReadPSMT8(0, 2, x, y) == static_cast<u8>((x * 3 + y * 5) & 0xFFu));
        }
    }

    // PSMT4 nibble round-trip
    vram.Clear();
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            vram.WritePSMT4(0, 2, x, y, static_cast<u8>((x + y) & 0x0Fu));
        }
    }
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            assert(vram.ReadPSMT4(0, 2, x, y) == static_cast<u8>((x + y) & 0x0Fu));
        }
    }

    std::cout << "[PASS] 4 MB Swizzled GS VRAM (PSMCT32, PSMCT16, PSMT8, PSMT4 round-trips)\n";
}

void TestSceSymbolRecognizer() {
    using analysis::SceLibrary;
    using analysis::SceSymbolRecognizer;

    const auto* start = SceSymbolRecognizer::Lookup("_start");
    assert(start != nullptr && start->library == SceLibrary::Crt0);
    const auto* gs = SceSymbolRecognizer::Lookup("sceGsResetGraph");
    assert(gs != nullptr && gs->library == SceLibrary::LibGraph);
    const auto* dma = SceSymbolRecognizer::Lookup("sceDmaSend");
    assert(dma != nullptr && dma->library == SceLibrary::LibDma);
    const auto* sif = SceSymbolRecognizer::Lookup("sceSifSetReg");
    assert(sif != nullptr && sif->library == SceLibrary::LibSif);

    assert(SceSymbolRecognizer::ClassifyPrefix("sceCdRead") == SceLibrary::LibCdvd);
    assert(SceSymbolRecognizer::ClassifyPrefix("scePadRead") == SceLibrary::LibPad);
    assert(SceSymbolRecognizer::ClassifyPrefix("sceSpu2Remote") == SceLibrary::LibSpu2);
    assert(!SceSymbolRecognizer::IsKnownSceSymbol("my_game_custom_func"));

    std::cout << "[PASS] SCE Symbol Recognizer (exact + prefix classification)\n";
}

}  // namespace

int main() {
    TestSyscallsViaRealElf();
    TestSwizzledGsVram();
    TestSceSymbolRecognizer();
    std::cout << "ALL v0.9.2 TESTS PASSED\n";
    return 0;
}
