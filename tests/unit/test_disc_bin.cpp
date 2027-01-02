#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <span>
#include <cstddef>
#include <vector>

namespace {
using ps2sdk::u8;
using ps2sdk::u32;

void WriteBothEndian32(std::vector<u8>& bytes, std::size_t offset, u32 value) {
    for (int i = 0; i < 4; ++i) bytes[offset + i] = static_cast<u8>((value >> (i * 8)) & 0xFFu);
    for (int i = 0; i < 4; ++i) bytes[offset + 4 + i] = static_cast<u8>((value >> ((3 - i) * 8)) & 0xFFu);
}

std::vector<u8> DirectoryRecord(u32 lba, u32 size, u8 flags, std::string_view name) {
    const auto name_size = name.size();
    const std::size_t record_size = 33 + name_size + ((name_size % 2 == 0) ? 1 : 0);
    std::vector<u8> record(record_size, 0);
    record[0] = static_cast<u8>(record_size);
    WriteBothEndian32(record, 2, lba);
    WriteBothEndian32(record, 10, size);
    record[18] = 126; record[19] = 1; record[20] = 1;
    record[25] = flags;
    record[28] = 1; record[30] = 1;
    record[32] = static_cast<u8>(name_size);
    std::copy(name.begin(), name.end(), record.begin() + 33);
    return record;
}

std::vector<u8> MakeDiscImage(bool raw_sectors) {
    constexpr std::size_t kSectorSize = 2048;
    std::array<std::vector<u8>, 22> sectors;
    for (auto& sector : sectors) sector.assign(kSectorSize, 0);

    auto& pvd = sectors[16];
    pvd[0] = 1;
    std::copy_n("CD001", 5, pvd.begin() + 1);
    pvd[6] = 1;
    const auto root_record = DirectoryRecord(20, 2048, 0x02, std::string_view("\0", 1));
    std::copy(root_record.begin(), root_record.end(), pvd.begin() + 156);
    sectors[17][0] = 0xFF;
    std::copy_n("CD001", 5, sectors[17].begin() + 1);
    sectors[17][6] = 1;

    const std::string cnf = "BOOT2 = cdrom0:\\SLUS_000.00;1\n";
    auto& root = sectors[20];
    std::size_t offset = 0;
    for (const auto& record : {
             DirectoryRecord(20, 2048, 0x02, std::string_view("\0", 1)),
             DirectoryRecord(20, 2048, 0x02, std::string_view("\1", 1)),
             DirectoryRecord(21, static_cast<u32>(cnf.size()), 0x00, "SYSTEM.CNF;1")}) {
        std::copy(record.begin(), record.end(), root.begin() + static_cast<std::ptrdiff_t>(offset));
        offset += record.size();
    }
    std::copy(cnf.begin(), cnf.end(), sectors[21].begin());

    std::vector<u8> image;
    if (!raw_sectors) {
        for (const auto& sector : sectors) image.insert(image.end(), sector.begin(), sector.end());
        return image;
    }
    for (const auto& sector : sectors) {
        image.insert(image.end(), 24, 0); // raw sector header/subheader
        image.insert(image.end(), sector.begin(), sector.end());
        image.insert(image.end(), 280, 0); // EDC/ECC + padding
    }
    return image;
}

std::filesystem::path WriteTempImage(const std::vector<u8>& image, const char* extension) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("ps2sdk_disc_" + std::to_string(stamp) + extension);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    return path;
}

void VerifyDiscLayout(bool raw) {
    const auto image = MakeDiscImage(raw);
    const auto path = WriteTempImage(image, raw ? ".bin" : ".iso");
    const auto head_size = std::min<std::size_t>(image.size(), 64u * 1024u);
    EXPECT_EQ(ps2sdk::elf::ClassifyBinaryFile(std::span<const u8>(image.data(), head_size)),
              ps2sdk::elf::BinaryFileKind::Iso9660);

    ps2sdk::cdvd::Iso9660Extractor extractor;
    const auto entries = extractor.ListEntries(path);
    ASSERT_TRUE(entries.Ok()) << entries.GetError().message;
    ASSERT_EQ(entries.Value().size(), 1u);
    EXPECT_EQ(entries.Value()[0].path, "SYSTEM.CNF");
    EXPECT_EQ(entries.Value()[0].extent_lba, 21u);

    const auto range = extractor.ExtractFileRange(path, entries.Value()[0], 7u, 8u);
    ASSERT_TRUE(range.Ok()) << range.GetError().message;
    ASSERT_EQ(range.Value().size(), 8u);
    EXPECT_EQ(std::string(range.Value().begin(), range.Value().end()), " cdrom0:");

    const auto cnf = extractor.ReadSystemCnf(path);
    ASSERT_TRUE(cnf.Ok()) << cnf.GetError().message;
    EXPECT_EQ(cnf.Value().boot2_path, "SLUS_000.00");
    const auto contents = extractor.ExtractFile(path, "SYSTEM.CNF");
    ASSERT_TRUE(contents.Ok()) << contents.GetError().message;
    EXPECT_FALSE(contents.Value().empty());
    std::filesystem::remove(path);
}
} // namespace

TEST(Ps2DiscBinTest, ReadsCookedIso2048Sectors) { VerifyDiscLayout(false); }
TEST(Ps2DiscBinTest, ReadsRawBin2352Sectors) { VerifyDiscLayout(true); }
