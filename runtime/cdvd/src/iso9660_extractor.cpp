#include "ps2sdk/cdvd/iso9660_extractor.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

namespace ps2sdk::cdvd {

namespace {

struct SectorLayout { std::streamoff sector_size = 2048; std::streamoff user_data_offset = 0; };
constexpr std::array<SectorLayout, 5> kCandidateLayouts{{{2048, 0}, {2352, 24}, {2352, 16}, {2448, 24}, {2448, 16}}};

struct RawIsoRecord {
    std::string path;
    u32 lba = 0;
    u32 size = 0;
    bool is_dir = false;
};

std::string NormalizeIsoName(std::string name) {
    const auto semi = name.find(';');
    if (semi != std::string::npos) {
        name.resize(semi);
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }
    return name;
}

std::string ToUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string Trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

Result<SectorLayout> DetectSectorLayout(std::ifstream& in, const std::filesystem::path& path) {
    std::array<u8, 6> signature{};
    for (const auto& layout : kCandidateLayouts) {
        const auto pvd_offset = 16 * layout.sector_size + layout.user_data_offset;
        in.clear(); in.seekg(pvd_offset, std::ios::beg);
        if (!in.read(reinterpret_cast<char*>(signature.data()), static_cast<std::streamsize>(signature.size()))) continue;
        if (signature[0] == 1 && signature[1] == 'C' && signature[2] == 'D' && signature[3] == '0' && signature[4] == '0' && signature[5] == '1') return layout;
    }
    return Result<SectorLayout>::Err(ErrorCode::InvalidFormat, "No ISO9660 PVD found (supported: 2048-byte ISO, 2352/2448-byte raw BIN (Mode 1/Mode 2))", path.string());
}

bool ReadUserData(std::ifstream& in, const SectorLayout& layout, u32 lba,
                  u64 file_offset, u32 byte_count, std::vector<u8>& out) {
    out.assign(byte_count, 0);
    std::size_t copied = 0;
    while (copied < byte_count) {
        const u64 logical_offset = static_cast<u64>(lba) * 2048u + file_offset + copied;
        const u64 sector_index = logical_offset / 2048u;
        const u64 in_sector = logical_offset % 2048u;
        const auto chunk = std::min<std::size_t>(byte_count - copied, 2048u - in_sector);
        const u64 physical_offset = sector_index * static_cast<u64>(layout.sector_size) + static_cast<u64>(layout.user_data_offset) + in_sector;
        if (physical_offset > static_cast<u64>(std::numeric_limits<std::streamoff>::max())) return false;
        in.clear(); in.seekg(static_cast<std::streamoff>(physical_offset), std::ios::beg);
        if (!in.read(reinterpret_cast<char*>(out.data() + copied), static_cast<std::streamsize>(chunk))) { out.clear(); return false; }
        copied += chunk;
    }
    return true;
}

Result<std::pair<u32, u32>> ReadRootExtent(std::ifstream& in, const std::filesystem::path& path, const SectorLayout& layout) {
    std::vector<u8> pvd;
    if (!ReadUserData(in, layout, 16, 0, 2048, pvd)) return Result<std::pair<u32, u32>>::Err(ErrorCode::InvalidFormat, "ISO image too small for Primary Volume Descriptor", path.string());
    u32 root_lba = 0, root_size = 0;
    ReadLe32(pvd, 156 + 2, root_lba); ReadLe32(pvd, 156 + 10, root_size);
    return std::make_pair(root_lba, root_size);
}

void WalkDirectory(
    std::ifstream& in,
    u32 dir_lba,
    u32 dir_size,
    const std::string& prefix,
    int depth,
    const SectorLayout& layout,
    std::set<u32>& visited_lbas,
    std::vector<RawIsoRecord>& out) {
    if (depth > 8 || dir_size == 0 || dir_size > 16u * 1024u * 1024u) {
        return;
    }
    if (!visited_lbas.insert(dir_lba).second) {
        return;
    }

    std::vector<u8> buf;
    if (!ReadUserData(in, layout, dir_lba, 0, dir_size, buf)) return;

    std::size_t off = 0;
    while (off < buf.size()) {
        const u8 rec_len = buf[off];
        if (rec_len == 0) {
            off = ((off / 2048) + 1) * 2048;
            continue;
        }
        if (off + rec_len > buf.size() || rec_len < 34) {
            break;
        }
        u32 child_lba = 0;
        u32 child_size = 0;
        ReadLe32(buf, off + 2, child_lba);
        ReadLe32(buf, off + 10, child_size);
        const u8 flags = buf[off + 25];
        const u8 name_len = buf[off + 32];
        if (off + 33 + name_len <= buf.size() && name_len > 0) {
            std::string raw_name(reinterpret_cast<const char*>(buf.data() + off + 33), name_len);
            if (!(name_len == 1 && (raw_name[0] == '\0' || raw_name[0] == '\1'))) {
                const bool is_dir = (flags & 0x02) != 0;
                const std::string clean = NormalizeIsoName(raw_name);
                const std::string full = prefix.empty() ? clean : (prefix + "/" + clean);
                out.push_back(RawIsoRecord{full, child_lba, child_size, is_dir});
                if (is_dir) {
                    WalkDirectory(in, child_lba, child_size, full, depth + 1, layout, visited_lbas, out);
                }
            }
        }
        off += rec_len;
    }
}

std::string NormalizeQueryPath(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    return ToUpperAscii(NormalizeIsoName(s));
}

}  // namespace

Result<std::vector<elf::IsoEntry>> Iso9660Extractor::ListEntries(
    const std::filesystem::path& iso_path) const {
    std::ifstream in(iso_path, std::ios::binary);
    if (!in) {
        return Result<std::vector<elf::IsoEntry>>::Err(
            ErrorCode::IoError, "Unable to open ISO image", iso_path.string());
    }
    const auto layout = DetectSectorLayout(in, iso_path);
    if (!layout.Ok()) return Result<std::vector<elf::IsoEntry>>::Err(layout.GetError().code, layout.GetError().message, iso_path.string());
    const auto root = ReadRootExtent(in, iso_path, layout.Value());
    if (!root.Ok()) {
        return Result<std::vector<elf::IsoEntry>>::Err(
            root.GetError().code, root.GetError().message, iso_path.string());
    }

    std::set<u32> visited;
    std::vector<RawIsoRecord> records;
    WalkDirectory(in, root.Value().first, root.Value().second, "", 0, layout.Value(), visited, records);

    std::vector<elf::IsoEntry> entries;
    entries.reserve(records.size());
    for (auto& r : records) {
        entries.push_back(elf::IsoEntry{std::move(r.path), r.size, r.is_dir, r.lba});
    }
    return entries;
}

Result<std::vector<u8>> Iso9660Extractor::ExtractFile(
    const std::filesystem::path& iso_path,
    const std::string& entry_path) const {
    std::ifstream in(iso_path, std::ios::binary);
    if (!in) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::IoError, "Unable to open ISO image", iso_path.string());
    }
    const auto layout = DetectSectorLayout(in, iso_path);
    if (!layout.Ok()) return Result<std::vector<u8>>::Err(layout.GetError().code, layout.GetError().message, iso_path.string());
    const auto root = ReadRootExtent(in, iso_path, layout.Value());
    if (!root.Ok()) {
        return Result<std::vector<u8>>::Err(
            root.GetError().code, root.GetError().message, iso_path.string());
    }

    std::set<u32> visited;
    std::vector<RawIsoRecord> records;
    WalkDirectory(in, root.Value().first, root.Value().second, "", 0, layout.Value(), visited, records);

    const std::string target = NormalizeQueryPath(entry_path);
    for (const auto& r : records) {
        if (!r.is_dir && NormalizeQueryPath(r.path) == target) {
            const elf::IsoEntry entry{r.path, r.size, r.is_dir, r.lba};
            return ExtractFileRange(iso_path, entry, 0u, r.size);
        }
    }
    return Result<std::vector<u8>>::Err(
        ErrorCode::InvalidArgument, "Entry not found in ISO9660 image: " + entry_path, iso_path.string());
}


Result<std::vector<u8>> Iso9660Extractor::ExtractFileRange(
    const std::filesystem::path& iso_path,
    const elf::IsoEntry& entry,
    u64 offset,
    std::size_t length) const {
    if (entry.is_directory) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::InvalidArgument, "Cannot read an ISO directory as a file", entry.path);
    }
    if (offset > entry.size_bytes) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::InvalidArgument, "ISO file read offset is beyond end of file", entry.path);
    }
    const u64 available = entry.size_bytes - offset;
    const u64 requested = std::min<u64>(available, static_cast<u64>(length));
    if (requested > std::numeric_limits<u32>::max()) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::InvalidArgument, "ISO file range exceeds supported read size", entry.path);
    }

    std::ifstream in(iso_path, std::ios::binary);
    if (!in) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::IoError, "Unable to open ISO image", iso_path.string());
    }
    const auto layout = DetectSectorLayout(in, iso_path);
    if (!layout.Ok()) {
        return Result<std::vector<u8>>::Err(
            layout.GetError().code, layout.GetError().message, iso_path.string());
    }
    std::vector<u8> data;
    if (requested != 0u && !ReadUserData(in, layout.Value(), entry.extent_lba,
                                          offset, static_cast<u32>(requested), data)) {
        return Result<std::vector<u8>>::Err(
            ErrorCode::IoError, "Failed reading requested ISO file range", entry.path);
    }
    return data;
}

SystemCnfInfo Iso9660Extractor::ParseSystemCnf(std::string_view content) {
    SystemCnfInfo info;
    std::istringstream iss{std::string(content)};
    std::string line;
    while (std::getline(iss, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = ToUpperAscii(Trim(line.substr(0, eq)));
        std::string val = Trim(line.substr(eq + 1));
        if (key == "BOOT2") {
            info.boot2_raw = val;
            std::string p = val;
            const auto colon = p.find(':');
            if (colon != std::string::npos) p = p.substr(colon + 1);
            std::replace(p.begin(), p.end(), '\\', '/');
            while (!p.empty() && p.front() == '/') p.erase(p.begin());
            info.boot2_path = NormalizeIsoName(p);
        } else if (key == "VMODE") {
            info.vmode = val;
        } else if (key == "VER") {
            info.version = val;
        }
    }
    return info;
}

Result<SystemCnfInfo> Iso9660Extractor::ReadSystemCnf(
    const std::filesystem::path& iso_path) const {
    const auto bytes_res = ExtractFile(iso_path, "SYSTEM.CNF");
    if (!bytes_res.Ok()) {
        return Result<SystemCnfInfo>::Err(
            bytes_res.GetError().code, bytes_res.GetError().message, iso_path.string());
    }
    const auto& b = bytes_res.Value();
    return ParseSystemCnf(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()));
}

}  // namespace ps2sdk::cdvd
