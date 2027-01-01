#pragma once

#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/types.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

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
        open_ = true;
        return true;
    }

    void Close() {
        iso_path_.clear();
        entries_.clear();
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
        const std::string target = ToUpper(NormalizePs2Path(ps2_path));
        for (const auto& e : entries_) {
            if (!e.is_directory && ToUpper(NormalizePs2Path(e.path)) == target) return true;
        }
        return false;
    }

    bool ReadFile(std::string_view ps2_path, std::vector<u8>& out_bytes, std::string* error = nullptr) {
        if (!open_) {
            if (error != nullptr) *error = "No ISO/BIN disc session is open";
            return false;
        }
        const std::string target = ToUpper(NormalizePs2Path(ps2_path));
        std::string matched;
        for (const auto& e : entries_) {
            if (!e.is_directory && ToUpper(NormalizePs2Path(e.path)) == target) {
                matched = e.path;
                break;
            }
        }
        if (matched.empty()) {
            if (error != nullptr) *error = "File not found on disc: " + NormalizePs2Path(ps2_path);
            return false;
        }
        auto res = extractor_.ExtractFile(iso_path_, matched);
        if (!res) {
            if (error != nullptr) *error = res.GetError().message;
            return false;
        }
        out_bytes = std::move(res.Value());
        ++read_count_;
        last_read_path_ = matched;
        return true;
    }

private:
    static std::string ToUpper(std::string s) {
        for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }

    cdvd::Iso9660Extractor extractor_;
    std::filesystem::path iso_path_;
    std::vector<elf::IsoEntry> entries_;
    bool open_ = false;
    u64 read_count_ = 0;
    std::string last_read_path_;
};

}  // namespace ps2sdk::homelab
