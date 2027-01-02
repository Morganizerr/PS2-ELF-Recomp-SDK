#include "ps2sdk/cdvd/disc_boot_loader.hpp"
#include "ps2sdk/homelab/homelab_session.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
using ps2sdk::u8;
using ps2sdk::u32;

void WriteBothEndian32(std::vector<u8>& bytes, std::size_t offset, u32 value) {
    for (int i = 0; i < 4; ++i) bytes[offset + static_cast<std::size_t>(i)] = static_cast<u8>(value >> (i * 8));
    for (int i = 0; i < 4; ++i) bytes[offset + 4u + static_cast<std::size_t>(i)] = static_cast<u8>(value >> ((3 - i) * 8));
}

std::vector<u8> Record(u32 lba, u32 size, u8 flags, const std::string& name) {
    const std::size_t length = 33u + name.size() + ((name.size() % 2u == 0u) ? 1u : 0u);
    std::vector<u8> record(length, 0);
    record[0] = static_cast<u8>(length);
    WriteBothEndian32(record, 2, lba);
    WriteBothEndian32(record, 10, size);
    record[25] = flags;
    record[32] = static_cast<u8>(name.size());
    std::copy(name.begin(), name.end(), record.begin() + 33);
    return record;
}

std::filesystem::path MakeBootableIso() {
    const auto elf = ps2sdk::homelab::HomebrewSession::BuildDemoSpriteElf();
    std::array<std::vector<u8>, 24> sectors;
    for (auto& sector : sectors) sector.assign(2048, 0);
    sectors[16][0] = 1;
    std::copy_n("CD001", 5, sectors[16].begin() + 1);
    sectors[16][6] = 1;
    const auto root = Record(20, 2048, 0x02, std::string(1, '\0'));
    std::copy(root.begin(), root.end(), sectors[16].begin() + 156);
    sectors[17][0] = 0xFF;
    std::copy_n("CD001", 5, sectors[17].begin() + 1);
    sectors[17][6] = 1;

    const std::string cnf = "BOOT2 = cdrom0:\\DEMO.ELF;1\n";
    std::size_t offset = 0;
    const std::array<std::vector<u8>, 4> records{{
        Record(20, 2048, 0x02, std::string(1, '\0')),
        Record(20, 2048, 0x02, std::string(1, '\1')),
        Record(21, static_cast<u32>(cnf.size()), 0, "SYSTEM.CNF;1"),
        Record(22, static_cast<u32>(elf.size()), 0, "DEMO.ELF;1")
    }};
    for (const auto& record : records) {
        std::copy(record.begin(), record.end(), sectors[20].begin() + static_cast<std::ptrdiff_t>(offset));
        offset += record.size();
    }
    std::copy(cnf.begin(), cnf.end(), sectors[21].begin());
    std::copy(elf.begin(), elf.end(), sectors[22].begin());

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() / ("ps2sdk_v0192_" + std::to_string(stamp) + ".iso");
    std::ofstream out(path, std::ios::binary);
    for (const auto& sector : sectors) out.write(reinterpret_cast<const char*>(sector.data()), static_cast<std::streamsize>(sector.size()));
    return path;
}
} // namespace

TEST(DiscBootLoaderV0192Test, ResolvesBoot2ExtractsElfAndLoadsSegments) {
    const auto path = MakeBootableIso();
    ps2sdk::ee::EeRuntime runtime;
    const auto loaded = ps2sdk::cdvd::LoadBootElfFromDisc(runtime, path);
    ASSERT_TRUE(loaded.Ok()) << loaded.GetError().message;
    EXPECT_EQ(loaded.Value().boot2_path, "DEMO.ELF");
    EXPECT_GT(loaded.Value().boot_elf_size, 0u);
    EXPECT_NE(loaded.Value().entry_point, 0u);
    EXPECT_NE(runtime.Read32(loaded.Value().entry_point), 0u);
    std::filesystem::remove(path);
}
