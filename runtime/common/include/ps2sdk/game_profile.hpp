#pragma once

#include "ps2sdk/result.hpp"
#include "ps2sdk/types.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace ps2sdk {

struct GameProfile {
    std::string game_id = "HOMEBREW-0001";
    std::string title = "Untitled PS2 Homebrew";
    std::string region = "FREE";

    std::string elf_path;
    GuestAddress entry_point = 0;

    u32 main_ram_mb = 32;
    u32 scratchpad_kb = 16;

    std::string execution_mode = "mixed";  // native | interpreter | mixed
    bool enable_trace = false;
    bool strict_unsupported_traps = true;

    std::string graphics_api = "vulkan";
    bool vsync = true;
    bool frame_pacing = true;
    bool audio_enabled = true;
    bool profiling = false;

    std::vector<std::string> compatibility_flags;

    [[nodiscard]] std::string ToToml() const {
        std::ostringstream out;
        out << "[game]\n"
            << "id = \"" << game_id << "\"\n"
            << "title = \"" << title << "\"\n"
            << "region = \"" << region << "\"\n\n"
            << "[elf]\n"
            << "path = \"" << elf_path << "\"\n"
            << "entry_point = \"0x" << std::hex << entry_point << std::dec << "\"\n\n"
            << "[memory]\n"
            << "main_ram_mb = " << main_ram_mb << "\n"
            << "scratchpad_kb = " << scratchpad_kb << "\n\n"
            << "[recompiler]\n"
            << "execution_mode = \"" << execution_mode << "\"\n"
            << "strict_unsupported_traps = " << (strict_unsupported_traps ? "true" : "false") << "\n\n"
            << "[runtime]\n"
            << "enable_trace = " << (enable_trace ? "true" : "false") << "\n"
            << "profiling = " << (profiling ? "true" : "false") << "\n\n"
            << "[graphics]\n"
            << "backend = \"" << graphics_api << "\"\n"
            << "vsync = " << (vsync ? "true" : "false") << "\n"
            << "frame_pacing = " << (frame_pacing ? "true" : "false") << "\n\n"
            << "[audio]\n"
            << "enabled = " << (audio_enabled ? "true" : "false") << "\n\n"
            << "[compatibility]\n"
            << "flags = [";
        for (std::size_t i = 0; i < compatibility_flags.size(); ++i) {
            if (i > 0) out << ", ";
            out << "\"" << compatibility_flags[i] << "\"";
        }
        out << "]\n";
        return out.str();
    }

    [[nodiscard]] static Result<GameProfile> ParseToml(std::string_view content) {
        GameProfile p;
        std::string section;
        std::istringstream iss{std::string(content)};
        std::string line;

        auto trim = [](std::string s) {
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
            return s;
        };
        auto unquote = [](std::string s) {
            if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
                return s.substr(1, s.size() - 2);
            }
            return s;
        };

        while (std::getline(iss, line)) {
            const auto hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            line = trim(line);
            if (line.empty()) continue;

            if (line.front() == '[' && line.back() == ']') {
                section = trim(line.substr(1, line.size() - 2));
                continue;
            }
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = trim(line.substr(0, eq));
            const std::string raw_val = trim(line.substr(eq + 1));
            const std::string val = unquote(raw_val);

            if (section == "game") {
                if (key == "id") p.game_id = val;
                else if (key == "title") p.title = val;
                else if (key == "region") p.region = val;
            } else if (section == "elf") {
                if (key == "path") p.elf_path = val;
                else if (key == "entry_point") {
                    p.entry_point = static_cast<GuestAddress>(std::strtoul(val.c_str(), nullptr, 0));
                }
            } else if (section == "memory") {
                if (key == "main_ram_mb") p.main_ram_mb = static_cast<u32>(std::strtoul(val.c_str(), nullptr, 10));
                else if (key == "scratchpad_kb") p.scratchpad_kb = static_cast<u32>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (section == "recompiler") {
                if (key == "execution_mode") p.execution_mode = val;
                else if (key == "strict_unsupported_traps") p.strict_unsupported_traps = (val == "true");
            } else if (section == "runtime") {
                if (key == "enable_trace") p.enable_trace = (val == "true");
                else if (key == "profiling") p.profiling = (val == "true");
            } else if (section == "graphics") {
                if (key == "backend") p.graphics_api = val;
                else if (key == "vsync") p.vsync = (val == "true");
                else if (key == "frame_pacing") p.frame_pacing = (val == "true");
            } else if (section == "audio") {
                if (key == "enabled") p.audio_enabled = (val == "true");
            } else if (section == "compatibility" && key == "flags") {
                if (raw_val.size() >= 2 && raw_val.front() == '[' && raw_val.back() == ']') {
                    std::istringstream items(raw_val.substr(1, raw_val.size() - 2));
                    std::string item;
                    while (std::getline(items, item, ',')) {
                        const std::string flag = unquote(trim(item));
                        if (!flag.empty()) p.compatibility_flags.push_back(flag);
                    }
                }
            }
        }
        return p;
    }

    [[nodiscard]] static Result<GameProfile> LoadFile(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) {
            return Result<GameProfile>::Err(ErrorCode::IoError, "Unable to open game profile", path.string());
        }
        std::ostringstream oss;
        oss << in.rdbuf();
        return ParseToml(oss.str());
    }
};

}  // namespace ps2sdk
