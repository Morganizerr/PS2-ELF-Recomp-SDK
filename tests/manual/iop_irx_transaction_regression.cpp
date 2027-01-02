#include "ps2sdk/iop/irx_loader.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {
void Put16(std::vector<ps2sdk::u8>& b, std::size_t o, std::uint16_t v) {
    b[o] = static_cast<ps2sdk::u8>(v);
    b[o + 1] = static_cast<ps2sdk::u8>(v >> 8);
}
void Put32(std::vector<ps2sdk::u8>& b, std::size_t o, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[o + i] = static_cast<ps2sdk::u8>(v >> (i * 8));
}

std::vector<ps2sdk::u8> MakeBadRelocationIrx() {
    constexpr std::size_t shoff = 52;
    constexpr std::size_t text_off = shoff + 4 * 40;
    constexpr std::size_t sym_off = text_off + 4;
    constexpr std::size_t rel_off = sym_off + 16;
    std::vector<ps2sdk::u8> b(rel_off + 8, 0);
    b[0] = 0x7f; b[1] = 'E'; b[2] = 'L'; b[3] = 'F';
    b[4] = 1; b[5] = 1; b[6] = 1;
    Put16(b, 16, ps2sdk::iop::kElfTypeRel);
    Put16(b, 18, ps2sdk::iop::kElfMachineMips);
    Put32(b, 20, 1);
    Put32(b, 32, static_cast<std::uint32_t>(shoff));
    Put16(b, 40, 52);
    Put16(b, 46, 40);
    Put16(b, 48, 4);

    // .text: allocatable 4-byte section at file offset text_off.
    const std::size_t text_sh = shoff + 40;
    Put32(b, text_sh + 4, ps2sdk::iop::kShtProgBits);
    Put32(b, text_sh + 8, ps2sdk::iop::kShfAlloc);
    Put32(b, text_sh + 16, static_cast<std::uint32_t>(text_off));
    Put32(b, text_sh + 20, 4);
    Put32(b, text_sh + 32, 4);
    Put32(b, text_off, 0x24020001u);

    // One null symbol table entry.
    const std::size_t sym_sh = shoff + 80;
    Put32(b, sym_sh + 4, ps2sdk::iop::kShtSymTab);
    Put32(b, sym_sh + 16, static_cast<std::uint32_t>(sym_off));
    Put32(b, sym_sh + 20, 16);
    Put32(b, sym_sh + 32, 4);
    Put32(b, sym_sh + 36, 16);

    // Relocation references .text and .symtab; relocation type 99 is unsupported.
    const std::size_t rel_sh = shoff + 120;
    Put32(b, rel_sh + 4, ps2sdk::iop::kShtRel);
    Put32(b, rel_sh + 16, static_cast<std::uint32_t>(rel_off));
    Put32(b, rel_sh + 20, 8);
    Put32(b, rel_sh + 24, 2);
    Put32(b, rel_sh + 28, 1);
    Put32(b, rel_sh + 32, 4);
    Put32(b, rel_sh + 36, 8);
    Put32(b, rel_off, 0);
    Put32(b, rel_off + 4, 99);
    return b;
}
}

int main() {
    ps2sdk::iop::IopRuntime iop;
    iop.Write32(ps2sdk::iop::IrxLoader::kDefaultIrxBase, 0xDEADBEEFu);
    ps2sdk::iop::IrxLoader loader;
    const auto bad = MakeBadRelocationIrx();
    std::string error;
    if (loader.LoadFromMemory(iop, "bad-module", bad, nullptr, &error)) {
        std::cerr << "FAIL: unsupported relocation unexpectedly loaded\n";
        return 1;
    }
    if (iop.Read32(ps2sdk::iop::IrxLoader::kDefaultIrxBase) != 0xDEADBEEFu) {
        std::cerr << "FAIL: failed IRX load modified IOP RAM\n";
        return 2;
    }
    if (!loader.Modules().empty()) {
        std::cerr << "FAIL: failed IRX load registered a module\n";
        return 3;
    }

    // A relocation that names symbol index 1 must be rejected because the
    // linked symbol table contains only its mandatory null symbol (index 0).
    auto bad_symbol = bad;
    Put32(bad_symbol, bad_symbol.size() - 4u, (1u << 8u) | 99u);
    error.clear();
    if (loader.LoadFromMemory(iop, "bad-symbol", bad_symbol, nullptr, &error)) {
        std::cerr << "FAIL: out-of-range symbol index unexpectedly loaded\n";
        return 4;
    }
    if (iop.Read32(ps2sdk::iop::IrxLoader::kDefaultIrxBase) != 0xDEADBEEFu) {
        std::cerr << "FAIL: bad symbol relocation modified IOP RAM\n";
        return 5;
    }

    // A malformed symbol-table entry size must be rejected rather than silently
    // interpreted as a standard 16-byte ELF32 symbol.
    auto malformed_symtab = bad;
    const std::size_t shoff = 52u;
    const std::size_t sym_sh = shoff + 2u * 40u;
    Put32(malformed_symtab, sym_sh + 36u, 8u);
    error.clear();
    if (loader.LoadFromMemory(iop, "bad-symtab-size", malformed_symtab, nullptr, &error)) {
        std::cerr << "FAIL: malformed symbol entry size unexpectedly loaded\n";
        return 6;
    }

    std::cout << "PASS: IRX load is transactional and ELF relocation metadata bounds are enforced\n";
    return 0;
}
