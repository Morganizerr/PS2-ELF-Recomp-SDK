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

std::vector<u8> MakeRecord(u32 lba, u32 size, u8 flags, const std::string& name) {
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
    auto boot_elf = ps2sdk::homelab::HomebrewSession::BuildDemoSpriteElf();
    std::array<std::vector<u8>, 24> sectors;
    for (auto& sector : sectors) sector.assign(2048, 0);

    sectors[16][0] = 1;
    std::copy_n("CD001", 5, sectors[16].begin() + 1);
    sectors[16][6] = 1;
    const auto root = MakeRecord(20, 2048, 0x02, std::string(1, '\0'));
    std::copy(root.begin(), root.end(), sectors[16].begin() + 156);
    sectors[17][0] = 0xFF;
    std::copy_n("CD001", 5, sectors[17].begin() + 1);
    sectors[17][6] = 1;

    const std::string cnf = "BOOT2 = cdrom0:\\DEMO.ELF;1\n";
    std::size_t offset = 0;
    const std::array<std::vector<u8>, 4> records{{
        MakeRecord(20, 2048, 0x02, std::string(1, '\0')),
        MakeRecord(20, 2048, 0x02, std::string(1, '\1')),
        MakeRecord(21, static_cast<u32>(cnf.size()), 0, "SYSTEM.CNF;1"),
        MakeRecord(22, static_cast<u32>(boot_elf.size()), 0, "DEMO.ELF;1")
    }};
    for (const auto& record : records) {
        std::copy(record.begin(), record.end(), sectors[20].begin() + static_cast<std::ptrdiff_t>(offset));
        offset += record.size();
    }
    std::copy(cnf.begin(), cnf.end(), sectors[21].begin());
    std::copy(boot_elf.begin(), boot_elf.end(), sectors[22].begin());

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() / ("ps2sdk_boot_" + std::to_string(stamp) + ".iso");
    std::ofstream out(path, std::ios::binary);
    for (const auto& sector : sectors) out.write(reinterpret_cast<const char*>(sector.data()), static_cast<std::streamsize>(sector.size()));
    return path;
}
} // namespace

TEST(HomebrewDiscBootTest, LoadsBoot2ElfFromIsoAndProducesDemoGsDraws) {
    const auto path = MakeBootableIso();
    ps2sdk::homelab::HomebrewSession session;
    ASSERT_TRUE(session.LoadElfOrDiscFromFile(path.string())) << session.LastError();
    EXPECT_TRUE(session.CanRun());
    EXPECT_NE(session.FormatStatusReport().find("DEMO.ELF"), std::string::npos);
    ASSERT_TRUE(session.Start());
    (void)session.StepFrame(10000); // clean program return is an expected stop condition
    EXPECT_GT(session.Bridge().Gs().draw_calls, 0u);
    std::filesystem::remove(path);
}
