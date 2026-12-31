#pragma once

#include "ps2sdk/elf/elf32_types.hpp"
#include "ps2sdk/types.hpp"

#include <cstring>
#include <string>
#include <vector>

namespace ps2sdk::test {

inline void AppendLe16(std::vector<u8>& buf, u16 v) {
    buf.push_back(static_cast<u8>(v & 0xFF));
    buf.push_back(static_cast<u8>((v >> 8) & 0xFF));
}

inline void AppendLe32(std::vector<u8>& buf, u32 v) {
    buf.push_back(static_cast<u8>(v & 0xFF));
    buf.push_back(static_cast<u8>((v >> 8) & 0xFF));
    buf.push_back(static_cast<u8>((v >> 16) & 0xFF));
    buf.push_back(static_cast<u8>((v >> 24) & 0xFF));
}

inline void WriteLe32At(std::vector<u8>& buf, std::size_t off, u32 v) {
    buf[off + 0] = static_cast<u8>(v & 0xFF);
    buf[off + 1] = static_cast<u8>((v >> 8) & 0xFF);
    buf[off + 2] = static_cast<u8>((v >> 16) & 0xFF);
    buf[off + 3] = static_cast<u8>((v >> 24) & 0xFF);
}

inline void WriteLe16At(std::vector<u8>& buf, std::size_t off, u16 v) {
    buf[off + 0] = static_cast<u8>(v & 0xFF);
    buf[off + 1] = static_cast<u8>((v >> 8) & 0xFF);
}

// Builds a clean-room synthetic PS2 ELF32 executable with:
// - 1 PT_LOAD|PF_R|PF_X program segment at 0x00100000
// - Sections: NULL, .text, .shstrtab, .strtab, .symtab, .rel.text
// - MIPS instructions: JAL 0x00100010, NOP, BEQ $zero,$zero,+1, NOP, JR $ra, NOP
inline std::vector<u8> BuildValidSyntheticPs2Elf() {
    using namespace ps2sdk::elf;

    std::vector<u8> buf;
    buf.resize(kElf32EhdrSize, 0);

    // Header ident
    buf[EI_MAG0] = ELFMAG0;
    buf[EI_MAG1] = ELFMAG1;
    buf[EI_MAG2] = ELFMAG2;
    buf[EI_MAG3] = ELFMAG3;
    buf[EI_CLASS] = ELFCLASS32;
    buf[EI_DATA] = ELFDATA2LSB;
    buf[EI_VERSION] = EV_CURRENT;

    // Code (.text) at vaddr 0x00100000
    const std::vector<u32> code = {
        0x0C040004u,  // 0x00100000: JAL 0x00100010
        0x00000000u,  // 0x00100004: NOP
        0x10000001u,  // 0x00100008: BEQ $zero, $zero, 0x00100010
        0x00000000u,  // 0x0010000C: NOP
        0x03E00008u,  // 0x00100010: JR $ra (callee)
        0x00000000u,  // 0x00100014: NOP
    };

    const u32 phoff = static_cast<u32>(buf.size());
    const u32 text_off = phoff + static_cast<u32>(kElf32PhdrSize);
    const u32 text_size = static_cast<u32>(code.size() * 4);
    const u32 text_vaddr = 0x00100000u;

    // Program Header (PT_LOAD | R | X)
    AppendLe32(buf, PT_LOAD);
    AppendLe32(buf, text_off);
    AppendLe32(buf, text_vaddr);
    AppendLe32(buf, text_vaddr);
    AppendLe32(buf, text_size);
    AppendLe32(buf, text_size);
    AppendLe32(buf, PF_R | PF_X);
    AppendLe32(buf, 0x10);

    // .text payload
    for (u32 w : code) {
        AppendLe32(buf, w);
    }

    // .shstrtab
    const u32 shstr_off = static_cast<u32>(buf.size());
    const std::string shstr_data(
        "\0.text\0.shstrtab\0.strtab\0.symtab\0.rel.text\0", 42);
    buf.insert(buf.end(), shstr_data.begin(), shstr_data.end());
    const u32 shstr_size = static_cast<u32>(shstr_data.size());

    // .strtab
    const u32 strtab_off = static_cast<u32>(buf.size());
    const std::string strtab_data("\0helper_fn\0", 11);
    buf.insert(buf.end(), strtab_data.begin(), strtab_data.end());
    const u32 strtab_size = static_cast<u32>(strtab_data.size());

    // .symtab (2 entries: NULL + helper_fn at 0x00100010)
    const u32 symtab_off = static_cast<u32>(buf.size());
    // Entry 0: NULL
    for (int i = 0; i < 4; ++i) AppendLe32(buf, 0);
    // Entry 1: helper_fn
    AppendLe32(buf, 1);           // st_name = "helper_fn"
    AppendLe32(buf, 0x00100010u); // st_value
    AppendLe32(buf, 8);           // st_size
    buf.push_back(static_cast<u8>((1u << 4) | STT_FUNC));  // STB_GLOBAL | STT_FUNC
    buf.push_back(0);
    AppendLe16(buf, 1);           // st_shndx = .text
    const u32 symtab_size = static_cast<u32>(2 * kElf32SymSize);

    // .rel.text (1 R_MIPS_26 relocation)
    const u32 rel_off = static_cast<u32>(buf.size());
    AppendLe32(buf, 0x00100000u);
    AppendLe32(buf, (1u << 8) | R_MIPS_26);
    const u32 rel_size = static_cast<u32>(kElf32RelSize);

    // Section headers (6 entries)
    const u32 shoff = static_cast<u32>(buf.size());
    auto add_shdr = [&](u32 name, u32 type, u32 flags, u32 addr, u32 off, u32 size,
                        u32 link, u32 info, u32 align, u32 entsize) {
        AppendLe32(buf, name);
        AppendLe32(buf, type);
        AppendLe32(buf, flags);
        AppendLe32(buf, addr);
        AppendLe32(buf, off);
        AppendLe32(buf, size);
        AppendLe32(buf, link);
        AppendLe32(buf, info);
        AppendLe32(buf, align);
        AppendLe32(buf, entsize);
    };

    add_shdr(0, SHT_NULL, 0, 0, 0, 0, 0, 0, 0, 0);
    add_shdr(1, SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, text_vaddr, text_off, text_size, 0, 0, 4, 0);
    add_shdr(7, SHT_STRTAB, 0, 0, shstr_off, shstr_size, 0, 0, 1, 0);
    add_shdr(17, SHT_STRTAB, 0, 0, strtab_off, strtab_size, 0, 0, 1, 0);
    add_shdr(25, SHT_SYMTAB, 0, 0, symtab_off, symtab_size, 3, 1, 4, static_cast<u32>(kElf32SymSize));
    add_shdr(33, SHT_REL, 0, 0, rel_off, rel_size, 4, 1, 4, static_cast<u32>(kElf32RelSize));

    // Fill ELF32 header fields
    WriteLe16At(buf, 16, ET_EXEC);
    WriteLe16At(buf, 18, EM_MIPS);
    WriteLe32At(buf, 20, EV_CURRENT);
    WriteLe32At(buf, 24, text_vaddr);
    WriteLe32At(buf, 28, phoff);
    WriteLe32At(buf, 32, shoff);
    WriteLe32At(buf, 36, EF_MIPS_ARCH_3 | EF_MIPS_MACH_5900);
    WriteLe16At(buf, 40, static_cast<u16>(kElf32EhdrSize));
    WriteLe16At(buf, 42, static_cast<u16>(kElf32PhdrSize));
    WriteLe16At(buf, 44, 1);
    WriteLe16At(buf, 46, static_cast<u16>(kElf32ShdrSize));
    WriteLe16At(buf, 48, 6);
    WriteLe16At(buf, 50, 2);  // shstrtab index

    return buf;
}

}  // namespace ps2sdk::test
