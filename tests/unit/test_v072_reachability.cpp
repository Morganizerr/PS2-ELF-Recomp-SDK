#include "ps2sdk/analysis/reachability.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace ps2sdk;

static void AppendLe32(std::vector<u8>& buf, u32 v) {
    buf.push_back(static_cast<u8>(v & 0xFF));
    buf.push_back(static_cast<u8>((v >> 8) & 0xFF));
    buf.push_back(static_cast<u8>((v >> 16) & 0xFF));
    buf.push_back(static_cast<u8>((v >> 24) & 0xFF));
}
static void WriteLe16At(std::vector<u8>& buf, std::size_t off, u16 v) {
    buf[off + 0] = static_cast<u8>(v & 0xFF);
    buf[off + 1] = static_cast<u8>((v >> 8) & 0xFF);
}
static void WriteLe32At(std::vector<u8>& buf, std::size_t off, u32 v) {
    buf[off + 0] = static_cast<u8>(v & 0xFF);
    buf[off + 1] = static_cast<u8>((v >> 8) & 0xFF);
    buf[off + 2] = static_cast<u8>((v >> 16) & 0xFF);
    buf[off + 3] = static_cast<u8>((v >> 24) & 0xFF);
}

int main() {
    using namespace elf;
    std::vector<u8> buf(kElf32EhdrSize, 0);
    buf[EI_MAG0] = ELFMAG0; buf[EI_MAG1] = ELFMAG1; buf[EI_MAG2] = ELFMAG2; buf[EI_MAG3] = ELFMAG3;
    buf[EI_CLASS] = ELFCLASS32; buf[EI_DATA] = ELFDATA2LSB; buf[EI_VERSION] = EV_CURRENT;

    // 0x00100000: addiu $sp, $sp, -16   (reachable entry + prologue)
    // 0x00100004: jal   0x00100014      (reachable, calls helper)
    // 0x00100008: nop                   (delay slot, reachable)
    // 0x0010000c: jr    $ra             (reachable return)
    // 0x00100010: addiu $sp, $sp, 16    (delay slot, reachable)
    // 0x00100014: addiu $v0, $zero, 7   (helper target, reachable)
    // 0x00100018: jr    $ra             (reachable)
    // 0x0010001c: nop                   (delay slot, reachable)
    // 0x00100020: 0x42ce0000            (float 103.0f embedded data — UNREACHABLE!)
    // 0x00100024: 0x000200e9            (fake data word — UNREACHABLE!)
    const std::vector<u32> code = {
        0x27BDFFF0u,
        0x0C040005u,
        0x00000000u,
        0x03E00008u,
        0x27BD0010u,
        0x24020007u,
        0x03E00008u,
        0x00000000u,
        0x42CE0000u,
        0x000200E9u,
    };

    const u32 phoff = static_cast<u32>(buf.size());
    const u32 text_off = phoff + static_cast<u32>(kElf32PhdrSize);
    const u32 text_size = static_cast<u32>(code.size() * 4);
    const u32 vaddr = 0x00100000u;

    AppendLe32(buf, PT_LOAD); AppendLe32(buf, text_off); AppendLe32(buf, vaddr); AppendLe32(buf, vaddr);
    AppendLe32(buf, text_size); AppendLe32(buf, text_size); AppendLe32(buf, PF_R | PF_X); AppendLe32(buf, 0x10);
    for (auto w : code) AppendLe32(buf, w);

    WriteLe16At(buf, 16, ET_EXEC); WriteLe16At(buf, 18, EM_MIPS); WriteLe32At(buf, 20, EV_CURRENT);
    WriteLe32At(buf, 24, vaddr); WriteLe32At(buf, 28, phoff);
    WriteLe32At(buf, 36, EF_MIPS_ARCH_3 | EF_MIPS_MACH_5900);
    WriteLe16At(buf, 40, static_cast<u16>(kElf32EhdrSize));
    WriteLe16At(buf, 42, static_cast<u16>(kElf32PhdrSize));
    WriteLe16At(buf, 44, 1);

    const auto analysis = ElfAnalyzer::AnalyzeBuffer(buf, "test_cfg.elf");
    assert(analysis.Ok());

    const auto reach = analysis::ReachabilityAnalyzer::Analyze(buf, analysis.Value());
    assert(reach.entry_seeds == 1);
    assert(reach.prologue_seeds == 1);
    assert(reach.jal_seeds == 1);
    assert(reach.IsReachable(0x00100000u));
    assert(reach.IsReachable(0x00100010u));  // jr $ra delay slot
    assert(reach.IsReachable(0x00100014u));  // jal target
    assert(reach.IsReachable(0x0010001cu));  // helper delay slot
    assert(!reach.IsReachable(0x00100020u)); // embedded float 103.0f
    assert(!reach.IsReachable(0x00100024u)); // embedded data word

    std::cout << "test_v072_reachability: PASS (reachable=" << reach.reachable_pcs.size()
              << ", total=" << reach.insn_map.size()
              << ", seeds=" << reach.TotalSeeds() << ")\n";
    return 0;
}
