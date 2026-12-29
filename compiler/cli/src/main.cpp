#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/game_profile.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/logger.hpp"
#include "ps2sdk/profiler/perf_metrics.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "ps2sdk/vulkan/vk_backend.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kSdkVersion = "0.5.1";

void PrintGlobalHelp() {
    std::cout
        << "PS2 ELF Recomp SDK CLI v" << kSdkVersion << "\n"
        << "Usage: ps2recomp <command> [options]  (alias: ps2sdk)\n\n"
        << "Commands (Implemented):\n"
        << "  init       Create a starter per-game profile (game.toml or JSON)\n"
        << "  extract    List ISO9660 entries from a PS2 disc image\n"
        << "  inspect    Inspect a binary file (detect ELF32/ISO9660) and print summary\n"
        << "  analyze    Run full PS2 ELF32 analysis (sections, segments, symbols, branches)\n"
        << "  recompile  Translate PS2 ELF32 executable into native C++20 source\n"
        << "  validate   Validate a PS2 ELF32 executable and exit non-zero on errors\n"
        << "  report     Generate a text or JSON analysis report to stdout or file\n"
        << "  benchmark  Run live EE + VU0 + GS/Vulkan staging workload benchmark\n\n"
        << "Commands (External Android SDK/NDK required):\n"
        << "  build      Show Android ARM64 build command\n"
        << "  package    Show Android APK packaging command\n\n"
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
    ps2sdk::GameProfile profile;
    std::string format = "toml";
    std::string out_path;

    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--id" && i + 1 < args.size()) profile.game_id = args[++i];
        else if (args[i] == "--region" && i + 1 < args.size()) profile.region = args[++i];
        else if (args[i] == "--title" && i + 1 < args.size()) profile.title = args[++i];
        else if (args[i] == "--elf" && i + 1 < args.size()) profile.elf_path = args[++i];
        else if (args[i] == "--format" && i + 1 < args.size()) format = args[++i];
        else if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2recomp init --id <GAME_ID> --region <REGION> [--title <TITLE>] "
                         "[--elf <ELF>] [--format toml|json] [--out <PATH>]\n";
            return 0;
        } else {
            ps2sdk::Logger::Instance().Error("cli", "Unknown option: " + args[i]);
            return 1;
        }
    }

    if (out_path.empty()) {
        out_path = (format == "json") ? "game_profile.json" : "game.toml";
    }

    std::ofstream out(out_path);
    if (!out) {
        ps2sdk::Logger::Instance().Error("cli", "Failed to write profile file: " + out_path);
        return 1;
    }

    if (format == "json") {
        out << "{\n"
            << "  \"$schema\": \"../schemas/game_profile.schema.json\",\n"
            << "  \"game_id\": \"" << ps2sdk::Logger::EscapeJson(profile.game_id) << "\",\n"
            << "  \"title\": \"" << ps2sdk::Logger::EscapeJson(profile.title) << "\",\n"
            << "  \"region\": \"" << ps2sdk::Logger::EscapeJson(profile.region) << "\",\n"
            << "  \"elf\": { \"path\": \"" << ps2sdk::Logger::EscapeJson(profile.elf_path)
            << "\", \"entry_point\": \"0x00000000\", \"sha256\": \"\" },\n"
            << "  \"memory\": { \"main_ram_mb\": 32, \"scratchpad_kb\": 16 },\n"
            << "  \"resource_dir\": \"assets/\",\n"
            << "  \"runtime\": { \"target_abi\": \"arm64-v8a\", \"graphics_api\": \"vulkan\", \"min_android_api\": 26 },\n"
            << "  \"compatibility_flags\": [],\n"
            << "  \"patches\": [],\n"
            << "  \"performance\": { \"frame_pacing\": true, \"vsync\": true, \"profiling\": false }\n"
            << "}\n";
    } else {
        out << profile.ToToml();
    }

    ps2sdk::Logger::Instance().Info("cli", "Created starter profile: " + out_path);
    return 0;
}

int CmdExtract(const std::vector<std::string>& args) {
    if (args.empty() || args[0] == "-h" || args[0] == "--help") {
        std::cout << "Usage: ps2recomp extract <iso-path>\n";
        return args.empty() ? 1 : 0;
    }
    ps2sdk::cdvd::Iso9660Extractor iso;
    const auto res = iso.ListEntries(args[0]);
    if (!res.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", res.GetError().message);
        return 1;
    }
    std::cout << "ISO9660 Entries (" << res.Value().size() << "):\n";
    for (const auto& e : res.Value()) {
        std::cout << "  " << (e.is_directory ? "[DIR] " : "[FILE] ") << e.path
                  << " (" << e.size_bytes << " bytes)\n";
    }
    return 0;
}

std::string FormatRecompileJsonReport(
    const std::string& input_path,
    const ps2sdk::recompiler::RecompileOutput& r) {
    std::ostringstream oss;
    oss << "{\n"
        << "  \"sdk_version\": \"" << kSdkVersion << "\",\n"
        << "  \"source\": \"" << ps2sdk::Logger::EscapeJson(input_path) << "\",\n"
        << "  \"function_count\": " << r.function_count << ",\n"
        << "  \"translated_instructions\": " << r.translated_instructions << ",\n"
        << "  \"unsupported_instructions\": " << r.unsupported_instructions << ",\n"
        << "  \"unsupported\": [\n";
    for (std::size_t i = 0; i < r.unsupported_report.size(); ++i) {
        const auto& u = r.unsupported_report[i];
        oss << "    {\"pc\":\"0x" << std::hex << std::setw(8) << std::setfill('0') << u.pc
            << "\",\"raw\":\"0x" << std::setw(8) << u.raw
            << "\",\"opcode\":\"0x" << std::setw(2) << static_cast<int>(u.primary_opcode)
            << std::dec << "\",\"category\":\"" << ps2sdk::Logger::EscapeJson(u.category)
            << "\",\"reason\":\"" << ps2sdk::Logger::EscapeJson(u.reason) << "\"}"
            << (i + 1 < r.unsupported_report.size() ? "," : "") << "\n";
    }
    oss << "  ]\n}\n";
    return oss.str();
}

int CmdRecompile(const std::vector<std::string>& args) {
    std::string input_path;
    std::string out_path = "recompiled_game.cpp";
    std::string report_path;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else if (args[i] == "--report" && i + 1 < args.size()) report_path = args[++i];
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2recomp recompile <path-to-elf> [--out <output.cpp>] [--report <report.json>]\n";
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

    if (!report_path.empty()) {
        std::ofstream rep(report_path);
        if (!rep) {
            ps2sdk::Logger::Instance().Error("cli", "Failed to write JSON report: " + report_path);
            return 1;
        }
        rep << FormatRecompileJsonReport(input_path, recomp.Value());
    }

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
            std::cout << "Usage: ps2recomp " << cmd << " <path-to-file> [--json]"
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
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::vu::VectorUnit vu0(0, 4096, 4096);
    ps2sdk::gs::GsState gs;
    ps2sdk::vulkan::GsVulkanBackend vk(gs);
    vk.Initialize({});

    // Load a small real EE loop into guest RAM:
    //   0x00100000: addiu $t0, $zero, 1000
    //   0x00100004: addiu $t1, $zero, 0
    // loop:
    //   0x00100008: bne   $t0, $zero, 0x00100008
    //   0x0010000C: addiu $t0, $t0, -1  (delay slot)
    //   0x00100010: jr    $ra
    //   0x00100014: nop
    ee.Write32(0x00100000u, 0x240803E8u);  // addiu $t0, $zero, 1000
    ee.Write32(0x00100004u, 0x24090000u);  // addiu $t1, $zero, 0
    ee.Write32(0x00100008u, 0x1500FFFFu);  // bne   $t0, $zero, 0x00100008
    ee.Write32(0x0010000Cu, 0x2508FFFFu);  // addiu $t0, $t0, -1
    ee.Write32(0x00100010u, 0x03E00008u);  // jr    $ra
    ee.Write32(0x00100014u, 0x00000000u);  // nop
    ee.SetGprU32(31, 0xFFFFFFFCu);

    const auto t0 = std::chrono::steady_clock::now();
    const std::size_t steps = ee.RunInterpreter(0x00100000u, 20000, 0xFFFFFFFCu);
    const auto t1 = std::chrono::steady_clock::now();
    const double ee_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    ps2sdk::profiler::FrameMetricsTracker tracker;
    vu0.SetVf(1, {1.f, 2.f, 3.f, 4.f});
    vu0.SetVf(2, {2.f, 3.f, 4.f, 5.f});
    for (int f = 0; f < 5; ++f) {
        const auto ft0 = std::chrono::steady_clock::now();
        vu0.VAdd(3, 1, 2);
        gs.ClearFramebuffer(0xFF102030u);
        gs.WriteReg(static_cast<ps2sdk::u8>(ps2sdk::gs::GsReg::Prim), 6u);  // Sprite
        gs.WriteReg(static_cast<ps2sdk::u8>(ps2sdk::gs::GsReg::Rgbaq), 0xFF00FF80u);
        gs.WriteReg(static_cast<ps2sdk::u8>(ps2sdk::gs::GsReg::Xyz2), (10u << 4) | ((10u << 4) << 16));
        gs.WriteReg(static_cast<ps2sdk::u8>(ps2sdk::gs::GsReg::Xyz2), (50u << 4) | ((50u << 4) << 16));
        vk.SubmitFrame();
        const auto ft1 = std::chrono::steady_clock::now();
        tracker.RecordFrameMs(std::chrono::duration<double, std::milli>(ft1 - ft0).count());
    }

    const auto snap = tracker.Compute(ee.MainRamSize(), 0, false);
    std::cout << "PS2 ELF Recomp SDK v" << kSdkVersion << " Live Micro-Benchmark:\n"
              << "  EE Steps Executed:   " << steps << " (" << ee.Stats().branch_count << " branches)\n"
              << "  EE Loop Time:        " << std::fixed << std::setprecision(3) << ee_ms << " ms\n"
              << "  VU0 Ops Executed:    " << vu0.OpsExecuted() << "\n"
              << "  GS Draw Calls:       " << gs.draw_calls << " (" << gs.pixels_written << " px)\n"
              << "  Vulkan Frames Staged:" << vk.FramesSubmitted() << "\n"
              << "  Avg Stage Frame:     " << snap.avg_frame_ms << " ms\n"
              << "  EE Main RAM:         " << (snap.ram_bytes / (1024 * 1024)) << " MB\n";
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
        if (arg == "--version") { std::cout << "ps2recomp " << kSdkVersion << "\n"; return 0; }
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
