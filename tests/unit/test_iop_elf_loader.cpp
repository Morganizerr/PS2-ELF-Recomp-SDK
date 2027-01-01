#include "ps2sdk/iop/iop_runtime.hpp"

#include <array>
#include <vector>
#include <gtest/gtest.h>

namespace {
void Put16(std::vector<ps2sdk::u8>& b, std::size_t o, ps2sdk::u16 v) {
    b[o] = static_cast<ps2sdk::u8>(v & 0xffu);
    b[o + 1] = static_cast<ps2sdk::u8>(v >> 8u);
}
void Put32(std::vector<ps2sdk::u8>& b, std::size_t o, ps2sdk::u32 v) {
    for (unsigned i = 0; i < 4; ++i) b[o + i] = static_cast<ps2sdk::u8>(v >> (i * 8u));
}
std::vector<ps2sdk::u8> MakeIopElf(ps2sdk::u32 vaddr = 0x100u) {
    std::vector<ps2sdk::u8> b(0x90u, 0u);
    b[0] = 0x7f; b[1] = 'E'; b[2] = 'L'; b[3] = 'F';
    b[4] = 1; b[5] = 1; b[6] = 1;
    Put16(b, 16, 2); Put16(b, 18, 8); Put32(b, 20, 1);
    Put32(b, 24, vaddr); Put32(b, 28, 52);
    Put16(b, 40, 52); Put16(b, 42, 32); Put16(b, 44, 1);
    Put32(b, 52, 1);       // PT_LOAD
    Put32(b, 56, 0x80);    // file offset
    Put32(b, 60, vaddr);   // virtual address
    Put32(b, 68, 4);       // file size
    Put32(b, 72, 8);       // memory size (4-byte BSS)
    Put32(b, 76, 5);       // flags
    Put32(b, 80, 4);       // alignment
    b[0x80] = 0x11; b[0x81] = 0x22; b[0x82] = 0x33; b[0x83] = 0x44;
    return b;
}
}  // namespace

TEST(IopElfLoaderTest, MapsLoadSegmentAndZeroFillsBss) {
    ps2sdk::iop::IopRuntime iop;
    const auto elf = MakeIopElf();
    ps2sdk::iop::IopModuleInfo module;
    std::string error;
    ASSERT_TRUE(iop.LoadElfModule("TEST.IRX", elf, &module, &error)) << error;
    EXPECT_EQ(module.name, "TEST.IRX");
    EXPECT_EQ(module.load_addr, 0x100u);
    EXPECT_EQ(module.entry_point, 0x100u);
    EXPECT_EQ(module.size, 8u);
    EXPECT_EQ(iop.Read8(0x100), 0x11u);
    EXPECT_EQ(iop.Read8(0x101), 0x22u);
    EXPECT_EQ(iop.Read8(0x102), 0x33u);
    EXPECT_EQ(iop.Read8(0x103), 0x44u);
    EXPECT_EQ(iop.Read32(0x104), 0u);
    ASSERT_NE(iop.FindModule("TEST.IRX"), nullptr);
    EXPECT_FALSE(iop.FindModule("TEST.IRX")->active);
}

TEST(IopElfLoaderTest, RejectsSegmentsOutsideIopRam) {
    ps2sdk::iop::IopRuntime iop;
    const auto elf = MakeIopElf(0x001FFFFCu);
    std::string error;
    EXPECT_FALSE(iop.LoadElfModule("BAD.IRX", elf, nullptr, &error));
    EXPECT_NE(error.find("outside supported 2 MiB IOP RAM aliases"), std::string::npos);
    EXPECT_EQ(iop.Modules().size(), 0u);
}

TEST(IopElfLoaderTest, RejectsNonMipsElf) {
    ps2sdk::iop::IopRuntime iop;
    auto elf = MakeIopElf();
    Put16(elf, 18, 3);
    std::string error;
    EXPECT_FALSE(iop.LoadElfModule("NOT_MIPS.IRX", elf, nullptr, &error));
    EXPECT_NE(error.find("not MIPS"), std::string::npos);
}

TEST(IopElfLoaderTest, RejectsRelocatableIrxInsteadOfTreatingItAsExecutable) {
    ps2sdk::iop::IopRuntime iop;
    auto elf = MakeIopElf();
    Put16(elf, 16, 1); // ET_REL: needs section allocation + relocation, not PT_LOAD mapping.
    std::string error;
    EXPECT_FALSE(iop.LoadElfModule("RELOC.IRX", elf, nullptr, &error));
    EXPECT_NE(error.find("ET_EXEC"), std::string::npos);
}

TEST(IopElfLoaderTest, SupportsIopKseg0Alias) {
    ps2sdk::iop::IopRuntime iop;
    const auto elf = MakeIopElf(0x80000100u);
    ps2sdk::iop::IopModuleInfo module;
    std::string error;
    ASSERT_TRUE(iop.LoadElfModule("ALIAS.IRX", elf, &module, &error)) << error;
    EXPECT_EQ(module.load_addr, 0x100u);
    EXPECT_EQ(module.entry_point, 0x100u);
    EXPECT_EQ(iop.Read32(0x80000100u), 0x44332211u);
}

TEST(IopElfLoaderTest, RejectsDuplicateModuleNames) {
    ps2sdk::iop::IopRuntime iop;
    const auto elf = MakeIopElf();
    ASSERT_TRUE(iop.LoadElfModule("DUP.IRX", elf));
    std::string error;
    EXPECT_FALSE(iop.LoadElfModule("DUP.IRX", elf, nullptr, &error));
    EXPECT_NE(error.find("already registered"), std::string::npos);
    EXPECT_EQ(iop.Modules().size(), 1u);
}

TEST(IopElfLoaderTest, RejectsOverlappingLoadSegments) {
    ps2sdk::iop::IopRuntime iop;
    auto elf = MakeIopElf();
    // Add a second PT_LOAD entry overlapping the first segment.
    elf.resize(0xA0u, 0u);
    Put16(elf, 44, 2);
    Put32(elf, 84, 1);       // PT_LOAD
    Put32(elf, 88, 0x80);    // file offset
    Put32(elf, 92, 0x104);   // overlapping address (first occupies 0x100..0x107)
    Put32(elf, 100, 4);      // filesz
    Put32(elf, 104, 4);      // memsz
    Put32(elf, 112, 4);      // alignment
    std::string error;
    EXPECT_FALSE(iop.LoadElfModule("OVERLAP.IRX", elf, nullptr, &error));
    EXPECT_NE(error.find("overlap"), std::string::npos);
}

TEST(IopRamAddressTest, RejectsAddressesOutsideDocumentedRamAliases) {
    ps2sdk::iop::IopRuntime iop;
    iop.Write32(0x100u, 0x12345678u);
    EXPECT_EQ(iop.Read32(0x100u), 0x12345678u);
    EXPECT_EQ(iop.Read32(0x80000100u), 0x12345678u);
    EXPECT_EQ(iop.Read32(0xA0000100u), 0x12345678u);
    EXPECT_EQ(iop.Read32(0x1F801000u), 0u); // MMIO must not alias RAM.
    EXPECT_EQ(iop.Read32(0x2000100u), 0u);  // Out-of-range KUSEG must not wrap.
    iop.Write32(0x1F801000u, 0xDEADBEEFu);
    EXPECT_EQ(iop.Read32(0x100u), 0x12345678u);
}

TEST(IopRamAddressTest, RejectsUnalignedAndCrossBoundaryWordAccess) {
    ps2sdk::iop::IopRuntime iop;
    iop.Write32(0x100u, 0xAABBCCDDu);
    EXPECT_EQ(iop.Read32(0x101u), 0u);
    iop.Write32(0x001FFFFEu, 0x11223344u);
    EXPECT_EQ(iop.Read32(0x001FFFFCu), 0u);
}

TEST(IopRamAddressTest, ByteRangesAcceptAliasesWithoutWrapping) {
    ps2sdk::iop::IopRuntime iop;
    const std::array<ps2sdk::u8, 3> input{1u, 2u, 3u};
    std::array<ps2sdk::u8, 3> output{};
    ASSERT_TRUE(iop.WriteBytes(0x80000100u, input));
    ASSERT_TRUE(iop.ReadBytes(0xA0000100u, output));
    EXPECT_EQ(output, input);
    EXPECT_FALSE(iop.WriteBytes(0x001FFFFFu, input));
    EXPECT_FALSE(iop.ReadBytes(0x1F801000u, output));
}

TEST(IopInterpreterTest, ExecutesBranchDelaySlotBeforeTakingTarget) {
    ps2sdk::iop::IopRuntime iop;
    iop.Write32(0x100u, 0x10000002u); // BEQ $zero,$zero,+2 -> 0x10c
    iop.Write32(0x104u, 0x24080007u); // ADDIU $t0,$zero,7 (delay slot)
    iop.Write32(0x10Cu, 0x24090009u); // ADDIU $t1,$zero,9
    iop.SetPc(0x100u);
    ASSERT_TRUE(iop.StepInstruction());
    EXPECT_EQ(iop.GetPc(), 0x104u);
    EXPECT_EQ(iop.GetGpr(8), 0u);
    ASSERT_TRUE(iop.StepInstruction());
    EXPECT_EQ(iop.GetPc(), 0x10Cu);
    EXPECT_EQ(iop.GetGpr(8), 7u);
    ASSERT_TRUE(iop.StepInstruction());
    EXPECT_EQ(iop.GetGpr(9), 9u);
}

TEST(IopInterpreterTest, JalStoresReturnAddressAfterDelaySlot) {
    ps2sdk::iop::IopRuntime iop;
    iop.Write32(0x100u, 0x0C000048u); // JAL 0x120
    iop.Write32(0x104u, 0x24080001u); // delay slot
    iop.SetPc(0x100u);
    ASSERT_TRUE(iop.StepInstruction());
    EXPECT_EQ(iop.GetGpr(31), 0x108u);
    EXPECT_EQ(iop.GetPc(), 0x104u);
    ASSERT_TRUE(iop.StepInstruction());
    EXPECT_EQ(iop.GetPc(), 0x120u);
    EXPECT_EQ(iop.GetGpr(8), 1u);
}
