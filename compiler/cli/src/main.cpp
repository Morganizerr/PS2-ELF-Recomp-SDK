#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/game_profile.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/logger.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/project/project_generator.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/vif/vif_packet.hpp"
#include "ps2sdk/profiler/perf_metrics.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "ps2sdk/vulkan/vk_backend.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {

constexpr std::string_view kSdkVersion = "0.19.36";

void PrintGlobalHelp() {
    std::cout
        << "PS2 ELF Recomp SDK CLI v" << kSdkVersion << "\n"
        << "Usage: ps2recomp <command> [options]  (alias: ps2sdk)\n\n"
        << "Commands (Implemented):\n"
        << "  init       Create a starter per-game profile (game.toml or JSON)\n"
        << "  extract    List ISO9660 entries from a PS2 disc image\n"
        << "  dependencies  Inventory BOOT2, IRX modules and disc resources\n"
        << "  inspect    Inspect a binary file (detect ELF32/ISO9660) and print summary\n"
        << "  analyze      Run full PS2 ELF32 analysis (sections, segments, symbols, branches)\n"
        << "  disassemble  Disassemble MIPS R5900 executable regions from a PS2 ELF32\n"
        << "  project      Generate a standalone per-game project directory\n"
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

std::vector<ps2sdk::u8> ReadFileHead(const std::filesystem::path& path, std::size_t count) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::vector<ps2sdk::u8> bytes(count);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(count));
    const auto got = in.gcount();
    bytes.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
    return bytes;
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
        std::cout << "Usage: ps2recomp extract <iso|bin-path>\n";
        return args.empty() ? 1 : 0;
    }
    ps2sdk::cdvd::Iso9660Extractor iso;
    const auto res = iso.ListEntries(args[0]);
    if (!res.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", res.GetError().message);
        return 1;
    }
    std::cout << "Disc Image Entries (" << res.Value().size() << "):\n";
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
    std::size_t statically_reachable_unsupported = 0;
    std::size_t suspected_embedded_data = 0;
    for (const auto& u : r.unsupported_report) {
        if (u.suspected_embedded_data) ++suspected_embedded_data;
        if (u.reachable_from_function_entry) statically_reachable_unsupported += u.count;
    }
    const std::size_t not_statically_reachable_unsupported =
        r.unsupported_instructions >= statically_reachable_unsupported
            ? r.unsupported_instructions - statically_reachable_unsupported : 0;
    oss << "{\n"
        << "  \"sdk_version\": \"" << kSdkVersion << "\",\n"
        << "  \"source\": \"" << ps2sdk::Logger::EscapeJson(input_path) << "\",\n"
        << "  \"generated_function_count\": " << r.function_count << ",\n"
        << "  \"generated_region_count\": " << r.function_count << ",\n"
        << "  \"generated_region_wrappers\": " << r.function_count << ",\n"
        << "  \"generated_dispatch_registration_count\": " << r.function_count << ",\n"
        << "  \"functions_analyzed\": " << r.functions_analyzed << ",\n"
        << "  \"excluded_data_function_count\": " << r.excluded_data_function_count << ",\n"
        << "  \"excluded_data_functions\": [\n";
    for (std::size_t i = 0; i < r.excluded_data_functions.size(); ++i) {
        const auto& excluded = r.excluded_data_functions[i];
        oss << "    {\"start_pc\":\"0x" << std::hex << excluded.start_pc
            << "\",\"end_pc\":\"0x" << excluded.end_pc << std::dec
            << "\",\"reason\":\"" << ps2sdk::Logger::EscapeJson(excluded.reason) << "\"}"
            << (i + 1 < r.excluded_data_functions.size() ? "," : "") << "\n";
    }
    oss << "  ],\n"
        << "  \"function_start_provenance\": {\n"
        << "    \"entry_point\": " << r.function_starts_from_entry_point << ",\n"
        << "    \"region_start\": " << r.function_starts_from_region_start << ",\n"
        << "    \"direct_call_target\": " << r.function_starts_from_direct_call << ",\n"
        << "    \"post_return_heuristic\": " << r.function_starts_from_post_return_heuristic << ",\n"
        << "    \"symbol\": " << r.function_starts_from_symbol << "\n"
        << "  },\n"
        << "  \"translated_instructions\": " << r.translated_instructions << ",\n"
        << "  \"unsupported_instructions\": " << r.unsupported_instructions << ",\n"
        << "  \"unsupported_reachable_from_function_entry\": " << statically_reachable_unsupported << ",\n"
        << "  \"unsupported_not_statically_reachable\": " << not_statically_reachable_unsupported << ",\n"
        << "  \"suspected_embedded_data_heuristic_count\": " << suspected_embedded_data << ",\n"
        << "  \"embedded_data_heuristic_note\": \"Post-return candidates with padding or unsupported-word evidence are separately listed as excluded data candidates; indirect-only code remains a residual risk.\",\n"
        << "  \"confirmed_unsupported\": " << r.confirmed_unsupported << ",\n"
        << "  \"probable_unsupported\": " << r.probable_unsupported << ",\n"
        << "  \"unknown_unsupported\": " << r.unknown_unsupported << ",\n"
        << "  \"function_emission_complete\": " << (r.function_count >= r.functions_analyzed ? "true" : "false") << ",\n"
        << "  \"export_ready_for_porting\": " << (r.unsupported_instructions == 0 && r.function_count >= r.functions_analyzed ? "true" : "false") << ",\n"
        << "  \"unsupported_analysis_note\": \"Reachability is based on statically known CFG edges; unreachable entries are not automatically classified as data. Executable-section membership does not prove every 32-bit word is an instruction.\",\n"
        << "  \"unsupported_opcode_summary\": [\n";
    struct OpcodeSummary { std::size_t total = 0; std::size_t reachable = 0; std::size_t not_reachable = 0; };
    std::map<unsigned, OpcodeSummary> opcode_summary;
    std::map<std::string, OpcodeSummary> category_summary;
    for (const auto& u : r.unsupported_report) {
        auto& op = opcode_summary[u.primary_opcode];
        auto& cat = category_summary[u.category];
        op.total += u.count; cat.total += u.count;
        if (u.reachable_from_function_entry) { op.reachable += u.count; cat.reachable += u.count; }
        else { op.not_reachable += u.count; cat.not_reachable += u.count; }
    }
    std::size_t summary_index = 0;
    for (const auto& [opcode, stats] : opcode_summary) {
        oss << "    {\"primary_opcode\":\"0x" << std::hex << std::setw(2) << std::setfill('0') << opcode
            << std::dec << "\",\"count\":" << stats.total
            << ",\"statically_reachable\":" << stats.reachable
            << ",\"not_statically_reachable\":" << stats.not_reachable << "}"
            << (++summary_index < opcode_summary.size() ? "," : "") << "\n";
    }
    oss << "  ],\n  \"unsupported_category_summary\": [\n";
    summary_index = 0;
    for (const auto& [category, stats] : category_summary) {
        oss << "    {\"category\":\"" << ps2sdk::Logger::EscapeJson(category)
            << "\",\"count\":" << stats.total
            << ",\"statically_reachable\":" << stats.reachable
            << ",\"not_statically_reachable\":" << stats.not_reachable << "}"
            << (++summary_index < category_summary.size() ? "," : "") << "\n";
    }
    oss << "  ],\n  \"unsupported_subopcode_summary\": [\n";
    struct SubopcodeSummary { std::size_t total = 0; std::size_t reachable = 0; };
    std::map<std::tuple<unsigned, unsigned, unsigned>, SubopcodeSummary> subopcode_summary;
    std::map<ps2sdk::u32, SubopcodeSummary> raw_encoding_summary;
    for (const auto& u : r.unsupported_report) {
        const unsigned rs = (u.raw >> 21u) & 0x1Fu;
        const unsigned funct = u.raw & 0x3Fu;
        auto& sub = subopcode_summary[{u.primary_opcode, rs, funct}];
        sub.total += u.count;
        if (u.reachable_from_function_entry) sub.reachable += u.count;
        auto& raw = raw_encoding_summary[u.raw];
        raw.total += u.count;
        if (u.reachable_from_function_entry) raw.reachable += u.count;
    }
    summary_index = 0;
    for (const auto& [key, stats] : subopcode_summary) {
        const auto [opcode, rs, funct] = key;
        oss << "    {\"primary_opcode\":\"0x" << std::hex << std::setw(2) << std::setfill('0') << opcode
            << "\",\"rs\":" << std::dec << rs << ",\"funct\":" << funct
            << ",\"count\":" << stats.total << ",\"statically_reachable\":" << stats.reachable << "}"
            << (++summary_index < subopcode_summary.size() ? "," : "") << "\n";
    }
    oss << "  ],\n  \"raw_encoding_frequency_summary\": [\n";
    std::vector<std::pair<ps2sdk::u32, SubopcodeSummary>> raw_sorted(raw_encoding_summary.begin(), raw_encoding_summary.end());
    std::sort(raw_sorted.begin(), raw_sorted.end(), [](const auto& a, const auto& b) {
        return a.second.total > b.second.total;
    });
    const std::size_t raw_limit = std::min<std::size_t>(64, raw_sorted.size());
    for (std::size_t i = 0; i < raw_limit; ++i) {
        const auto& [raw, stats] = raw_sorted[i];
        oss << "    {\"raw\":\"0x" << std::hex << std::setw(8) << std::setfill('0') << raw
            << "\",\"count\":" << std::dec << stats.total
            << ",\"statically_reachable\":" << stats.reachable << "}"
            << (i + 1 < raw_limit ? "," : "") << "\n";
    }
    oss << "  ],\n  \"unsupported\": [\n";
    for (std::size_t i = 0; i < r.unsupported_report.size(); ++i) {
        const auto& u = r.unsupported_report[i];
        oss << "    {\"pc\":\"0x" << std::hex << std::setw(8) << std::setfill('0') << u.pc
            << "\",\"raw\":\"0x" << std::setw(8) << u.raw
            << "\",\"opcode\":\"0x" << std::setw(2) << static_cast<int>(u.primary_opcode)
            << std::dec << "\",\"category\":\"" << ps2sdk::Logger::EscapeJson(u.category)
            << "\",\"reason\":\"" << ps2sdk::Logger::EscapeJson(u.reason)
            << "\",\"confidence\":\"" << ps2sdk::elf::CodeConfidenceToString(u.confidence)
            << "\",\"source_region\":\"" << ps2sdk::Logger::EscapeJson(u.source_region)
            << "\",\"function\":\"" << ps2sdk::Logger::EscapeJson(u.function_name)
            << "\",\"count\":" << u.count
            << ",\"reachable_from_function_entry\":" << (u.reachable_from_function_entry ? "true" : "false")
            << ",\"suspected_embedded_data\":" << (u.suspected_embedded_data ? "true" : "false")
            << ",\"data_heuristic_reason\":\"" << ps2sdk::Logger::EscapeJson(u.data_heuristic_reason) << "\"}"
            << (i + 1 < r.unsupported_report.size() ? "," : "") << "\n";
    }
    oss << "  ]\n}\n";
    return oss.str();
}

int CmdRecompile(const std::vector<std::string>& args) {
    std::string input_path;
    std::string out_path = "recompiled_game.cpp";
    std::string report_path;
    bool require_complete = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else if (args[i] == "--report" && i + 1 < args.size()) report_path = args[++i];
        else if (args[i] == "--require-complete") require_complete = true;
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2recomp recompile <path-to-elf|iso|bin> [--out <output.cpp>] [--report <report.json>] [--require-complete]\n"
                      << "  --require-complete  Return failure when any instruction remains unsupported.\n";
            return 0;
        } else if (input_path.empty()) {
            input_path = args[i];
        }
    }
    if (input_path.empty() || !std::filesystem::exists(input_path)) {
        ps2sdk::Logger::Instance().Error("cli", "Valid input ELF path required.");
        return 1;
    }
    std::vector<ps2sdk::u8> elf_bytes;
    std::string elf_source = input_path;
    const auto input_head = ReadFileHead(input_path, 64u * 1024u);
    if (input_head.size() >= 4 && input_head[0] == 0x7F && input_head[1] == 'E' &&
        input_head[2] == 'L' && input_head[3] == 'F') {
        elf_bytes = ReadFileAll(input_path);
        if (elf_bytes.size() > 128u * 1024u * 1024u) {
            ps2sdk::Logger::Instance().Error("cli", "ELF exceeds the 128 MB safety limit.");
            return 1;
        }
    } else {
        // Disc images are streamed by the CDVD reader; do not load multi-GB ISO/BIN files into RAM.
        ps2sdk::cdvd::Iso9660Extractor disc;
        const auto boot = disc.ReadSystemCnf(input_path);
        if (!boot.Ok() || boot.Value().boot2_path.empty()) {
            ps2sdk::Logger::Instance().Error("cli", "Input is neither an ELF32 file nor a readable PS2 ISO/BIN with SYSTEM.CNF BOOT2.");
            return 1;
        }
        const auto extracted = disc.ExtractFile(input_path, boot.Value().boot2_path);
        if (!extracted.Ok()) {
            ps2sdk::Logger::Instance().Error("cli", "Failed to extract BOOT2: " + extracted.GetError().message);
            return 1;
        }
        elf_bytes = extracted.Value();
        elf_source += "!" + boot.Value().boot2_path;
        std::cout << "Extracted BOOT2: " << boot.Value().boot2_path << " (" << elf_bytes.size() << " bytes)\n";
    }
    if (elf_bytes.empty()) {
        ps2sdk::Logger::Instance().Error("cli", "Input ELF is empty or could not be read.");
        return 1;
    }
    const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, elf_source);
    if (!analysis.Ok() || !analysis.Value().valid_ps2_elf) {
        ps2sdk::Logger::Instance().Error("cli", "Extracted/direct input failed PS2 ELF32 validation.");
        return 1;
    }
    const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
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

    if (require_complete && (recomp.Value().unsupported_instructions != 0 ||
                             recomp.Value().function_count < recomp.Value().functions_analyzed)) {
        ps2sdk::Logger::Instance().Error(
            "cli", "Strict recompilation failed: " + std::to_string(recomp.Value().unsupported_instructions) +
                       " unsupported instruction(s); " + std::to_string(recomp.Value().functions_analyzed) +
                       " functions analyzed but only " + std::to_string(recomp.Value().function_count) +
                       " generated function(s). Output and report were retained for analysis.");
        return 2;
    }

    ps2sdk::Logger::Instance().Info(
        "cli",
        "Recompiled " + std::to_string(recomp.Value().function_count) + " function(s), " +
            std::to_string(recomp.Value().translated_instructions) + " translated, " +
            std::to_string(recomp.Value().unsupported_instructions) + " unsupported -> " + out_path);
    return 0;
}


int CmdDependencies(const std::vector<std::string>& args) {
    if (args.empty() || args[0] == "-h" || args[0] == "--help") {
        std::cout << "Usage: ps2recomp dependencies <iso|bin-path> [--json] [--out <file>]\n";
        return args.empty() ? 1 : 0;
    }
    const std::filesystem::path image_path(args[0]);
    bool json = false;
    std::string out_path;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--json") json = true;
        else if (args[i] == "--out" && i + 1 < args.size()) out_path = args[++i];
        else {
            ps2sdk::Logger::Instance().Error("cli", "Unknown dependencies option: " + args[i]);
            return 1;
        }
    }

    ps2sdk::cdvd::Iso9660Extractor disc;
    const auto entries = disc.ListEntries(image_path);
    if (!entries.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", entries.GetError().message);
        return 1;
    }
    const auto boot = disc.ReadSystemCnf(image_path);
    const std::string boot_path = boot.Ok() ? boot.Value().boot2_path : std::string{};
    std::size_t irx_count = 0;
    std::size_t elf_count = 0;
    std::size_t resource_count = 0;
    std::ostringstream report;

    if (json) {
        report << "{\n  \"sdk_version\": \"" << kSdkVersion << "\",\n"
               << "  \"image\": \"" << ps2sdk::Logger::EscapeJson(image_path.string()) << "\",\n"
               << "  \"boot2\": \"" << ps2sdk::Logger::EscapeJson(boot_path) << "\",\n"
               << "  \"entries\": [\n";
    } else {
        report << "PS2 Disc Dependency Inventory\nImage: " << image_path.string()
               << "\nBOOT2: " << (boot_path.empty() ? "NOT FOUND" : boot_path)
               << "\nEntries:\n";
    }

    for (std::size_t i = 0; i < entries.Value().size(); ++i) {
        const auto& entry = entries.Value()[i];
        std::string lower = entry.path;
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::string normalized_boot = boot_path;
        for (char& c : normalized_boot) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool is_irx = lower.size() >= 4 && lower.substr(lower.size() - 4) == ".irx";
        const bool is_elf = (lower.size() >= 4 && lower.substr(lower.size() - 4) == ".elf") ||
                            (!normalized_boot.empty() && lower == normalized_boot);
        const bool is_system_cnf = lower == "system.cnf";
        if (is_irx) ++irx_count;
        if (is_elf) ++elf_count;
        if (!entry.is_directory && !is_irx && !is_elf && !is_system_cnf) ++resource_count;
        if (json) {
            report << "    {\"path\":\"" << ps2sdk::Logger::EscapeJson(entry.path)
                   << "\",\"directory\":" << (entry.is_directory ? "true" : "false")
                   << ",\"size_bytes\":" << entry.size_bytes
                   << ",\"kind\":\"" << (is_irx ? "irx" : (is_elf ? "elf" : (is_system_cnf ? "system_cnf" : (entry.is_directory ? "directory" : "resource")))) << "\"}"
                   << (i + 1 < entries.Value().size() ? "," : "") << "\n";
        } else {
            report << "  " << (is_irx ? "[IRX] " : (is_elf ? "[ELF] " : (is_system_cnf ? "[CNF] " : (entry.is_directory ? "[DIR] " : "[RES] "))))
                   << entry.path << " (" << entry.size_bytes << " bytes)\n";
        }
    }
    if (json) {
        report << "  ],\n  \"summary\": {\"entry_count\":" << entries.Value().size()
               << ",\"irx_count\":" << irx_count << ",\"elf_count\":" << elf_count
               << ",\"resource_count\":" << resource_count << "}\n}\n";
    } else {
        report << "\nSummary: " << entries.Value().size() << " entries, " << irx_count
               << " IRX, " << elf_count << " ELF, " << resource_count << " other files\n"
               << "Note: inventory only; this does not prove runtime dependencies or loadability.\n";
    }

    if (!out_path.empty()) {
        std::ofstream out(out_path);
        if (!out) return 1;
        out << report.str();
    } else {
        std::cout << report.str();
    }
    return boot_path.empty() ? 2 : 0;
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

    if (cmd == "inspect") {
        const auto head = ReadFileHead(input_path, 64u * 1024u);
        const auto kind = ps2sdk::elf::ClassifyBinaryFile(head);
        if (kind == ps2sdk::elf::BinaryFileKind::Iso9660) {
            ps2sdk::cdvd::Iso9660Extractor disc;
            const auto cnf = disc.ReadSystemCnf(input_path);
            const auto entries = disc.ListEntries(input_path);
            std::cout << "Disc image: ISO9660 / raw BIN\n";
            if (cnf.Ok()) std::cout << "BOOT2: " << cnf.Value().boot2_raw << "\nELF path: " << cnf.Value().boot2_path << "\n";
            if (entries.Ok()) std::cout << "Entries: " << entries.Value().size() << "\n";
            else std::cout << "Directory read error: " << entries.GetError().message << "\n";
            return entries.Ok() ? 0 : 1;
        }
        if (kind != ps2sdk::elf::BinaryFileKind::Elf32) {
            std::cout << "File kind: " << ps2sdk::elf::BinaryFileKindToString(kind) << "\n";
            return 1;
        }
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

int CmdDisassemble(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cout << "Usage: ps2recomp disassemble <ELF_PATH> [--limit <N>]\n";
        return 1;
    }
    std::size_t limit = 64;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--limit" && i + 1 < args.size()) limit = static_cast<std::size_t>(std::stoul(args[++i]));
    }
    const auto bytes = ReadFileAll(args[0]);
    if (bytes.empty()) {
        ps2sdk::Logger::Instance().Error("cli", "Failed to read ELF file: " + args[0]);
        return 1;
    }
    const auto res = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, args[0]);
    if (!res.Ok() || !res.Value().valid_ps2_elf) {
        ps2sdk::Logger::Instance().Error("cli", "Invalid PS2 ELF32: " + args[0]);
        return 1;
    }
    std::size_t printed = 0;
    for (const auto& reg : res.Value().executable_regions) {
        const auto insns = ps2sdk::elf::ElfAnalyzer::ExtractInstructions(bytes, reg);
        if (!insns.Ok()) continue;
        std::cout << "; Region " << reg.source_name << " @ 0x" << std::hex << reg.start_vaddr << std::dec << "\n";
        for (const auto& iw : insns.Value()) {
            const auto d = ps2sdk::mips::R5900Decoder::Decode(iw.vaddr, iw.raw);
            std::cout << "  0x" << std::hex << std::setw(8) << std::setfill('0') << d.pc
                      << "  " << std::setw(8) << d.raw << std::dec << "  "
                      << ps2sdk::mips::R5900Decoder::Disassemble(d) << "\n";
            if (++printed >= limit) return 0;
        }
    }
    return 0;
}

int CmdProjectCreate(const std::vector<std::string>& args) {
    ps2sdk::GameProfile profile;
    std::string out_dir = "game_project";
    std::string input_path;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--id" && i + 1 < args.size()) profile.game_id = args[++i];
        else if (args[i] == "--region" && i + 1 < args.size()) profile.region = args[++i];
        else if (args[i] == "--title" && i + 1 < args.size()) profile.title = args[++i];
        else if (args[i] == "--out" && i + 1 < args.size()) out_dir = args[++i];
        else if ((args[i] == "--input" || args[i] == "--elf") && i + 1 < args.size()) input_path = args[++i];
        else if (args[i] == "-h" || args[i] == "--help") {
            std::cout << "Usage: ps2recomp project --input <elf|iso|bin> --id <GAME_ID> [--title <TITLE>] [--region <REGION>] [--out <directory>]\n"
                      << "       --elf remains as a compatibility alias for --input.\n";
            return 0;
        } else {
            ps2sdk::Logger::Instance().Error("cli", "Unknown project option: " + args[i]);
            return 1;
        }
    }

    if (input_path.empty()) {
        ps2sdk::Logger::Instance().Error("cli", "A game input is required. Use --input <ELF|ISO|BIN>.");
        return 1;
    }
    if (!std::filesystem::exists(input_path)) {
        ps2sdk::Logger::Instance().Error("cli", "Game input does not exist: " + input_path);
        return 1;
    }

    std::vector<ps2sdk::u8> elf_bytes;
    const auto head = ReadFileHead(input_path, 64u * 1024u);
    if (head.size() >= 4 && head[0] == 0x7F && head[1] == 'E' && head[2] == 'L' && head[3] == 'F') {
        elf_bytes = ReadFileAll(input_path);
    } else {
        ps2sdk::cdvd::Iso9660Extractor disc;
        const auto boot = disc.ReadSystemCnf(input_path);
        if (!boot.Ok() || boot.Value().boot2_path.empty()) {
            ps2sdk::Logger::Instance().Error("cli", "Input is not a valid ELF or readable PS2 ISO/BIN with SYSTEM.CNF BOOT2.");
            return 1;
        }
        const auto extracted = disc.ExtractFile(input_path, boot.Value().boot2_path);
        if (!extracted.Ok()) {
            ps2sdk::Logger::Instance().Error("cli", "Failed to extract BOOT2: " + extracted.GetError().message);
            return 1;
        }
        elf_bytes = extracted.Value();
        std::cout << "Extracted BOOT2: " << boot.Value().boot2_path << " (" << elf_bytes.size() << " bytes)\n";
    }

    if (elf_bytes.empty()) {
        ps2sdk::Logger::Instance().Error("cli", "Game input produced an empty ELF.");
        return 1;
    }
    const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(elf_bytes, input_path);
    if (!analysis.Ok() || !analysis.Value().valid_ps2_elf) {
        ps2sdk::Logger::Instance().Error("cli", "Game input did not contain a valid PS2 ELF32 executable.");
        return 1;
    }
    const auto r = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(elf_bytes, analysis.Value());
    if (!r.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", "ELF recompilation failed: " + r.GetError().message);
        return 1;
    }

    profile.elf_path = input_path;
    const auto gen = ps2sdk::project::ProjectGenerator::Generate(out_dir, profile, r.Value());
    if (!gen.Ok()) {
        ps2sdk::Logger::Instance().Error("cli", gen.GetError().message);
        return 1;
    }
    std::cout << "Generated per-game project in " << gen.Value().root_dir.string()
              << " (" << gen.Value().files_written << " files); "
              << r.Value().translated_instructions << " translated, "
              << r.Value().unsupported_instructions << " unsupported.\n";
    if (r.Value().unsupported_instructions != 0) {
        std::cout << "PORTING STATUS: NOT READY — resolve unsupported instructions before treating this export as port-ready.\n";
    }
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
    const auto scene = vk.RenderTestScene(160, 120);

    ps2sdk::iop::IopRuntime iop;
    iop.Write32(0x00001000u, 0x24080005u);  // addiu $t0, $zero, 5
    iop.Write32(0x00001004u, 0x25090007u);  // addiu $t1, $t0, 7
    iop.SetPc(0x00001000u);
    const std::size_t iop_steps = iop.RunSteps(2);

    ps2sdk::vif::VifState vif_state;
    const std::array<ps2sdk::u32, 3> vif_words = {0x01000104u, 0x0700ABCDu, 0x14000000u};
    ps2sdk::vif::VifPacketDecoder::DecodeWords(vif_words, vif_state);

    ps2sdk::spu2::Spu2State spu2;
    std::array<ps2sdk::u8, 16> adpcm{};
    adpcm[0] = 0x00;  // predict 0, shift 0
    adpcm[1] = 0x02;  // loop flag
    adpcm[2] = 0x33;
    spu2.WriteRamBlock(0, adpcm);
    spu2.cores[0][0].start_addr = 0;
    spu2.KeyOn(0, 0);
    std::array<ps2sdk::i16, 56> pcm{};
    spu2.MixSamples(pcm);

    std::cout << "PS2 ELF Recomp SDK v" << kSdkVersion << " Live Micro-Benchmark:\n"
              << "  EE Steps Executed:   " << steps << " (" << ee.Stats().branch_count << " branches)\n"
              << "  EE Loop Time:        " << std::fixed << std::setprecision(3) << ee_ms << " ms\n"
              << "  VU0 Ops Executed:    " << vu0.OpsExecuted() << "\n"
              << "  IOP Steps Executed:  " << iop_steps << " ($t1=" << iop.GetGpr(9) << ")\n"
              << "  VIF Cmds Processed:  " << vif_state.commands_processed << "\n"
              << "  GS Draw Calls:       " << gs.draw_calls << " (" << gs.pixels_written << " px)\n"
              << "  Vulkan Test Scene:   " << (scene.passed ? "PASS" : "FAIL") << " (" << scene.fb_width << "x" << scene.fb_height << ")\n"
              << "  Vulkan Frames Staged:" << vk.FramesSubmitted() << "\n"
              << "  SPU2 ADPCM Blocks:   " << spu2.adpcm_blocks_decoded << " (" << spu2.frames_mixed << " frames)\n"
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
    if (command == "dependencies") return CmdDependencies(remaining);
    if (command == "inspect")   return CmdAnalyzeLike("inspect", remaining);
    if (command == "analyze")   return CmdAnalyzeLike("analyze", remaining);
    if (command == "validate")  return CmdAnalyzeLike("validate", remaining);
    if (command == "report")      return CmdAnalyzeLike("report", remaining);
    if (command == "disassemble") return CmdDisassemble(remaining);
    if (command == "project")     return CmdProjectCreate(remaining);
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
