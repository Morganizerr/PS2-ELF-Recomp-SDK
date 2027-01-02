#pragma once

#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/types.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace ps2sdk::homelab {

// Keeps the source PS2 ISO/BIN disc session open after BOOT2 extraction so CDVD/LOADFILE/FILEIO
// services can resolve real files and IRX modules instead of returning dummy success.
class DiscSession {
public:
    DiscSession() = default;

    [[nodiscard]] static std::string NormalizePs2Path(std::string_view raw) {
        std::string s(raw);
        // Strip common PS2 device prefixes case-insensitively. Games use
        // cdrom:, cdrom0:, and mixed-case spellings in IRX/loadfile requests.
        const auto starts_with_ci = [&](std::string_view prefix) {
            if (s.size() < prefix.size()) return false;
            for (std::size_t i = 0; i < prefix.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(s[i])) !=
                    std::tolower(static_cast<unsigned char>(prefix[i]))) return false;
            }
            return true;
        };
        for (const std::string_view prefix : {"cdrom0:", "cdrom:"}) {
            if (starts_with_ci(prefix)) { s.erase(0, prefix.size()); break; }
        }
        // Normalize backslashes to forward slashes and strip leading slashes
        for (char& ch : s) {
            if (ch == '\\') ch = '/';
        }
        while (!s.empty() && s.front() == '/') s.erase(s.begin());
        // Strip ISO9660 version suffix ";1"
        if (const auto semi = s.find(';'); semi != std::string::npos) {
            s.resize(semi);
        }
        return s;
    }

    bool Open(const std::filesystem::path& iso_path, std::string* error = nullptr) {
        Close();
        auto entries_res = extractor_.ListEntries(iso_path);
        if (!entries_res) {
            if (error != nullptr) *error = entries_res.GetError().message;
            return false;
        }
        iso_path_ = iso_path;
        entries_ = std::move(entries_res.Value());
        entry_index_.clear();
        entry_index_.reserve(entries_.size());
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (!entries_[i].is_directory) {
                entry_index_.emplace(ToUpper(NormalizePs2Path(entries_[i].path)), i);
            }
        }
        open_ = true;
        return true;
    }

    void Close() {
        iso_path_.clear();
        entries_.clear();
        entry_index_.clear();
        open_ = false;
        read_count_ = 0;
        last_read_path_.clear();
    }

    [[nodiscard]] bool IsOpen() const noexcept { return open_; }
    [[nodiscard]] const std::filesystem::path& IsoPath() const noexcept { return iso_path_; }
    [[nodiscard]] std::size_t EntryCount() const noexcept { return entries_.size(); }
    [[nodiscard]] u64 ReadCount() const noexcept { return read_count_; }
    [[nodiscard]] const std::string& LastReadPath() const noexcept { return last_read_path_; }

    [[nodiscard]] bool HasFile(std::string_view ps2_path) const {
        if (!open_) return false;
        return entry_index_.find(ToUpper(NormalizePs2Path(ps2_path))) != entry_index_.end();
    }

    [[nodiscard]] bool GetFileSize(std::string_view ps2_path, u64& out_size) const {
        if (!open_) return false;
        const auto found = entry_index_.find(ToUpper(NormalizePs2Path(ps2_path)));
        if (found == entry_index_.end() || found->second >= entries_.size()) return false;
        out_size = entries_[found->second].size_bytes;
        return true;
    }

    bool ReadFileRange(std::string_view ps2_path, u64 offset, std::size_t length,
                       std::vector<u8>& out_bytes, std::string* error = nullptr) {
        if (!open_) {
            if (error != nullptr) *error = "No ISO/BIN disc session is open";
            return false;
        }
        const std::string normalized = NormalizePs2Path(ps2_path);
        const auto found = entry_index_.find(ToUpper(normalized));
        if (found == entry_index_.end() || found->second >= entries_.size()) {
            if (error != nullptr) *error = "File not found on disc: " + normalized;
            return false;
        }
        const auto& entry = entries_[found->second];
        auto res = extractor_.ExtractFileRange(iso_path_, entry, offset, length);
        if (!res) {
            if (error != nullptr) *error = res.GetError().message;
            return false;
        }
        out_bytes = std::move(res.Value());
        ++read_count_;
        last_read_path_ = entry.path;
        return true;
    }

    bool ReadFile(std::string_view ps2_path, std::vector<u8>& out_bytes, std::string* error = nullptr) {
        u64 size = 0;
        if (!GetFileSize(ps2_path, size) || size > static_cast<u64>(static_cast<std::size_t>(-1))) {
            if (error != nullptr) *error = "File not found or too large on disc: " + NormalizePs2Path(ps2_path);
            return false;
        }
        return ReadFileRange(ps2_path, 0u, static_cast<std::size_t>(size), out_bytes, error);
    }

private:
    static std::string ToUpper(std::string s) {
        for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }

    cdvd::Iso9660Extractor extractor_;
    std::filesystem::path iso_path_;
    std::vector<elf::IsoEntry> entries_;
    std::unordered_map<std::string, std::size_t> entry_index_;
    bool open_ = false;
    u64 read_count_ = 0;
    std::string last_read_path_;
};

}  // namespace ps2sdk::homelab
