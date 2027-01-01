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
    EXPECT_NE(error.find("outside 2 MiB IOP RAM"), std::string::npos);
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
