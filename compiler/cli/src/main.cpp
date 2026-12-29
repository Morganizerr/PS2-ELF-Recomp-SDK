#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/logger.hpp"
#include "ps2sdk/profiler/perf_metrics.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kSdkVersion = "0.2.0";

void PrintGlobalHelp() {
    std::cout
        << "PS2 ELF Recomp SDK CLI v" << kSdkVersion << "\n"
        << "Usage: ps2sdk <command> [options]\n\n"
        << "Commands (Implemented):\n"
        << "  init       Create a starter per-game profile JSON\n"
        << "  extract    List ISO9660 root entries from a PS2 disc image\n"
        << "  inspect    Inspect a binary file (detect ELF32/ISO9660) and print summary\n"
        << "  analyze    Run full PS2 ELF32 analysis (sections, segments, symbols, branches)\n"
        << "  recompile  Translate PS2 ELF32 executable into native C++20 source\n"
        << "  validate   Validate a PS2 ELF32 executable and exit non-zero on errors\n"
        << "  report     Generate a text or JSON analysis report to stdout or file\n"
        << "  benchmark  Run synthetic EE/profiler telemetry benchmark\n\n"
        << "Commands (External Android SDK/NDK required):\n"
        << "  build      Generate Android game build instructions\n"
        << "  package    Package Android APK via Gradle + NDK\n\n"
        << "Global Options:\n"
        << "  --log-level <trace|debug|info|warn|error|off>\n"
        << "  --log-json\n"
        << "  -h, --help\n"
        << "  --version\n";
}

bool ParseLogLevel(std::string_view s, ps2sdk::LogLevel& out) {
    if (s == "trace") { out = ps2sdk::LogLevel::Trace; return true; }
    if (s == "debug") { out = ps2sdk::LogLevel::Debug; return true; }
    if (s == "info")  { out = ps2sdk::LogLevel::Info;  return true; }
    if (s == "warn")  { out = ps2sdk::LogLevel::Warn;  return true; }
    if (s == "error") { out = ps2sdk::LogLevel::Error; return true; }
    if (s == "off")   { out = ps2sdk::LogLevel::Off;   return true; }
    return false;
}

std::vector<ps2sdk::u8> ReadFileAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto sz = in.tellg();
    if (sz <= 0) return {};
    std::vector<ps2sdk::u8> buf(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(buf.data()), sz);
    return buf;
}

int CmdInit(const std::vector<std::string>& args) {
    std::string id = "HOMEBREW-0001";
    std::string region = "FREE";
    std::string title = "Untitled PS2 Homebrew";
    std::string out_path = "game_profile.json";

    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--id" && i + 1 < args.size()) id = args[++i];
        else if (args[i] == "--region" && i + 1 < args.size()) region = args[++i];
        else if (args[i] == "--title" && i + 1 < args.size()) title = args[++i];
        else if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2sdk init --id <GAME_ID> --region <REGION> [--title <TITLE>] [--out <PATH>]\n";
            return 0;
        } else {
            ps2sdk::Logger::Instance().Error("cli", "Unknown option: " + args[i]);
            return 1;
        }
    }

    std::ofstream out(out_path);
    if (!out) {
        ps2sdk::Logger::Instance().Error("cli", "Failed to write profile file: " + out_path);
        return 1;
    }

    out << "{\n"
        << "  \"$schema\": \"../schemas/game_profile.schema.json\",\n"
        << "  \"game_id\": \"" << ps2sdk::Logger::EscapeJson(id) << "\",\n"
        << "  \"title\": \"" << ps2sdk::Logger::EscapeJson(title) << "\",\n"
        << "  \"region\": \"" << ps2sdk::Logger::EscapeJson(region) << "\",\n"
        << "  \"elf\": { \"path\": \"\", \"entry_point\": \"0x00000000\", \"sha256\": \"\" },\n"
        << "  \"memory\": { \"main_ram_mb\": 32, \"scratchpad_kb\": 16 },\n"
        << "  \"resource_dir\": \"assets/\",\n"
        << "  \"runtime\": { \"target_abi\": \"arm64-v8a\", \"graphics_api\": \"vulkan\", \"min_android_api\": 26 },\n"
        << "  \"compatibility_flags\": [],\n"
        << "  \"patches\": [],\n"
        << "  \"performance\": { \"frame_pacing\": true, \"vsync\": true, \"profiling\": false }\n"
        << "}\n";

    ps2sdk::Logger::Instance().Info("cli", "Created starter profile: " + out_path);
    return 0;
}

int CmdExtract(const std::vector<std::string>& args) {
    if (args.empty() || args[0] == "-h" || args[0] == "--help") {
        std::cout << "Usage: ps2sdk extract <iso-path>\n";
        return args.empty() ? 1 : 0;
    }
    ps2sdk::cdvd::Iso9660Extractor iso;
    const auto res = iso.ListEntries(args[0]);
    if (!res.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", res.GetError().message);
        return 1;
    }
    std::cout << "ISO9660 Root Entries (" << res.Value().size() << "):\n";
    for (const auto& e : res.Value()) {
        std::cout << "  " << (e.is_directory ? "[DIR] " : "[FILE] ") << e.path
                  << " (" << e.size_bytes << " bytes)\n";
    }
    return 0;
}

int CmdRecompile(const std::vector<std::string>& args) {
    std::string input_path;
    std::string out_path = "recompiled_game.cpp";
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2sdk recompile <path-to-elf> [--out <output.cpp>]\n";
            return 0;
        } else if (input_path.empty()) {
            input_path = args[i];
        }
    }
    if (input_path.empty() || !std::filesystem::exists(input_path)) {
        ps2sdk::Logger::Instance().Error("cli", "Valid input ELF path required.");
        return 1;
    }
    const auto bytes = ReadFileAll(input_path);
    const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, input_path);
    if (!analysis.Ok() || !analysis.Value().valid_ps2_elf) {
        ps2sdk::Logger::Instance().Error("cli", "Input ELF failed validation.");
        return 1;
    }
    const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(bytes, analysis.Value());
    if (!recomp.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", recomp.GetError().message);
        return 1;
    }
    std::ofstream out(out_path);
    if (!out) {
        ps2sdk::Logger::Instance().Error("cli", "Failed to write output C++: " + out_path);
        return 1;
    }
    out << recomp.Value().cpp_source;
    ps2sdk::Logger::Instance().Info(
        "cli",
        "Recompiled " + std::to_string(recomp.Value().function_count) + " region(s), " +
            std::to_string(recomp.Value().translated_instructions) + " translated, " +
            std::to_string(recomp.Value().unsupported_instructions) + " unsupported -> " + out_path);
    return 0;
}

int CmdAnalyzeLike(std::string_view cmd, const std::vector<std::string>& args) {
    std::string input_path;
    std::string out_path;
    bool json = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2sdk " << cmd << " <path-to-file> [--json]"
                      << (cmd == "report" ? " [--out <file>]" : "") << "\n";
            return 0;
        } else if (args[i] == "--json") json = true;
        else if (args[i] == "--out" && i + 1 < args.size() && cmd == "report") out_path = args[++i];
        else if (input_path.empty()) input_path = args[i];
    }

    if (input_path.empty() || !std::filesystem::exists(input_path)) {
        ps2sdk::Logger::Instance().Error("cli", "File not found: " + input_path);
        return 1;
    }

    const auto res = ps2sdk::elf::ElfAnalyzer::AnalyzeFile(input_path);
    if (!res.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", res.GetError().message);
        return 1;
    }
    const std::string output = json ? res.Value().FormatJsonReport() : res.Value().FormatTextReport();
    if (!out_path.empty()) {
        std::ofstream out(out_path);
        if (!out) return 1;
        out << output;
    } else {
        std::cout << output;
    }
    if (cmd == "validate" && !res.Value().valid_ps2_elf) return 1;
    return 0;
}

int CmdBenchmark() {
    ps2sdk::profiler::FrameMetricsTracker tracker;
    for (int i = 0; i < 100; ++i) {
        tracker.RecordFrameMs(i == 99 ? 25.0 : 16.6);
    }
    const auto s = tracker.Compute(32ull * 1024ull * 1024ull, 0, false);
    std::cout << "Benchmark Telemetry (Synthetic Reference):\n"
              << "  Average FPS: " << s.average_fps << "\n"
              << "  1% Low FPS:  " << s.one_percent_low_fps << "\n"
              << "  Avg Frame:   " << s.avg_frame_ms << " ms\n"
              << "  RAM Tracked: " << (s.ram_bytes / (1024 * 1024)) << " MB\n"
              << "  Underruns:   " << s.audio_underruns << "\n"
              << "  Throttling:  " << (s.thermal_throttling ? "YES" : "NO") << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        PrintGlobalHelp();
        return 1;
    }
    std::vector<std::string> remaining;
    std::string command;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--version") { std::cout << "ps2sdk " << kSdkVersion << "\n"; return 0; }
        else if (arg == "--log-json") ps2sdk::Logger::Instance().SetFormat(ps2sdk::LogFormat::Json);
        else if (arg == "--log-level" && i + 1 < argc) {
            ps2sdk::LogLevel lvl = ps2sdk::LogLevel::Info;
            if (!ParseLogLevel(argv[++i], lvl)) return 1;
            ps2sdk::Logger::Instance().SetLevel(lvl);
        } else if (command.empty() && (arg == "-h" || arg == "--help")) { PrintGlobalHelp(); return 0; }
        else if (command.empty()) command = std::move(arg);
        else remaining.push_back(std::move(arg));
    }

    if (command == "init")      return CmdInit(remaining);
    if (command == "extract")   return CmdExtract(remaining);
    if (command == "inspect")   return CmdAnalyzeLike("inspect", remaining);
    if (command == "analyze")   return CmdAnalyzeLike("analyze", remaining);
    if (command == "validate")  return CmdAnalyzeLike("validate", remaining);
    if (command == "report")    return CmdAnalyzeLike("report", remaining);
    if (command == "recompile") return CmdRecompile(remaining);
    if (command == "benchmark") return CmdBenchmark();
    if (command == "build" || command == "package") {
        ps2sdk::Logger::Instance().Info(
            "cli", "Run 'gradle :app:assembleDebug' inside android/ with JDK 17 + Android SDK/NDK installed.");
        return 0;
    }

    ps2sdk::Logger::Instance().Error("cli", "Unknown command: " + command);
    PrintGlobalHelp();
    return 1;
}
