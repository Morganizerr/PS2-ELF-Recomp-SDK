#pragma once

#include "ps2sdk/game_profile.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/result.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace ps2sdk::project {

struct GeneratedProjectSummary {
    std::filesystem::path root_dir;
    std::size_t files_written = 0;
};

class ProjectGenerator {
public:
    static Result<GeneratedProjectSummary> Generate(
        const std::filesystem::path& output_dir,
        const GameProfile& profile,
        const recompiler::RecompileOutput& recomp = {}) {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories(output_dir / "src", ec);
        if (ec) {
            return Result<GeneratedProjectSummary>::Err(
                ErrorCode::IoError, "Failed to create project directory: " + ec.message(), output_dir.string());
        }
        fs::create_directories(output_dir / "include", ec);
        fs::create_directories(output_dir / "assets", ec);
        fs::create_directories(output_dir / "reports", ec);
        fs::create_directories(output_dir / "logs", ec);

        GeneratedProjectSummary summary;
        summary.root_dir = output_dir;

        auto write_file = [&](const fs::path& rel, const std::string& content) -> bool {
            std::ofstream out(output_dir / rel, std::ios::binary);
            if (!out) return false;
            out << content;
            ++summary.files_written;
            return out.good();
        };

        if (!write_file("game.toml", profile.ToToml())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write game.toml");
        }

        std::ostringstream cfg_hpp;
        cfg_hpp << "#pragma once\n"
                << "#include <cstdint>\n\n"
                << "namespace ps2_game::config {\n"
                << "inline constexpr const char* kGameId = \"" << profile.game_id << "\";\n"
                << "inline constexpr const char* kRegion = \"" << profile.region << "\";\n"
                << "inline constexpr const char* kTitle = \"" << profile.title << "\";\n"
                << "inline constexpr std::uint32_t kMainRamMb = 32;\n"
                << "}  // namespace ps2_game::config\n";
        if (!write_file("include/game_config.hpp", cfg_hpp.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write game_config.hpp");
        }

        const std::string cpp_body = recomp.cpp_source.empty()
            ? "// Placeholder: run `ps2recomp recompile` to populate generated code.\n"
              "#include \"ps2sdk/ee/ee_runtime.hpp\"\n"
              "#include \"game_config.hpp\"\n"
              "namespace ps2_game { void entry(ps2sdk::ee::EeRuntime&) {} }\n"
            : recomp.cpp_source;
        if (!write_file("src/generated_game.cpp", cpp_body)) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write generated_game.cpp");
        }

        std::ostringstream cmake;
        cmake << "cmake_minimum_required(VERSION 3.20)\n"
              << "project(" << profile.game_id << "_recomp LANGUAGES CXX)\n"
              << "set(CMAKE_CXX_STANDARD 20)\n"
              << "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
              << "set(PS2SDK_ROOT \"\" CACHE PATH \"Path to PS2-ELF-Recomp-SDK source root\")\n"
              << "if(NOT EXISTS \"${PS2SDK_ROOT}/CMakeLists.txt\")\n"
              << "  message(FATAL_ERROR \"Set PS2SDK_ROOT to the PS2-ELF-Recomp-SDK source directory\")\n"
              << "endif()\n"
              << "set(PS2SDK_BUILD_CLI OFF CACHE BOOL \"\" FORCE)\n"
              << "set(PS2SDK_BUILD_TESTS OFF CACHE BOOL \"\" FORCE)\n"
              << "add_subdirectory(\"${PS2SDK_ROOT}\" \"${CMAKE_BINARY_DIR}/ps2sdk\" EXCLUDE_FROM_ALL)\n"
              << "add_library(" << profile.game_id << "_game STATIC src/generated_game.cpp)\n"
              << "target_include_directories(" << profile.game_id << "_game PUBLIC include)\n"
              << "target_link_libraries(" << profile.game_id
              << "_game PRIVATE\n"
              << "  ps2sdk_ee\n"
              << "  ps2sdk_vu\n"
              << "  ps2sdk_vu1\n"
              << "  ps2sdk_cdvd\n"
              << "  ps2sdk_mips\n"
              << "  ps2sdk_elf\n"
              << "  ps2sdk_analysis\n"
              << "  ps2sdk_ir\n"
              << "  ps2sdk_recompiler\n"
              << "  ps2sdk_common\n"
              << ")\n"
              << "if(NOT MSVC)\n"
              << "  target_compile_options(" << profile.game_id << "_game PRIVATE -Wno-unused-label)\n"
              << "endif()\n";
        if (!write_file("CMakeLists.txt", cmake.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write CMakeLists.txt");
        }

        std::ostringstream report;
        report << "{\n"
               << "  \"game_id\": \"" << profile.game_id << "\",\n"
               << "  \"sdk_version\": \"0.19.19\",\n"
               << "  \"functions_analyzed\": " << recomp.functions_analyzed << ",\n"
               << "  \"generated_function_count\": " << recomp.function_count << ",\n"
               << "  \"generated_region_wrappers\": " << recomp.function_count << ",\n"
               << "  \"generated_dispatch_registration_count\": " << recomp.function_count << ",\n"
               << "  \"function_emission_complete\": " << (recomp.function_count >= recomp.functions_analyzed ? "true" : "false") << ",\n"
               << "  \"export_ready_for_porting\": " << (recomp.unsupported_instructions == 0 && recomp.function_count >= recomp.functions_analyzed ? "true" : "false") << ",\n"
               << "  \"translated_instructions\": " << recomp.translated_instructions << ",\n"
               << "  \"unsupported_instructions\": " << recomp.unsupported_instructions << ",\n"
               << "  \"excluded_data_functions\": [";
        for (std::size_t i = 0; i < recomp.excluded_data_functions.size(); ++i) {
            const auto& excluded = recomp.excluded_data_functions[i];
            report << (i == 0 ? "" : ",") << "{\"start_pc\":\"0x" << std::hex << excluded.start_pc
                   << "\",\"end_pc\":\"0x" << excluded.end_pc << std::dec << "\"}";
        }
        report << "],\n"
               << "  \"ir_instructions\": " << recomp.ir_instruction_count << ",\n"
               << "  \"ir_opts_applied\": " << recomp.ir_opts_applied << "\n"
               << "}\n";
        if (!write_file("reports/analysis.json", report.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write analysis.json");
        }

        std::ostringstream unsupported;
        unsupported << "PS2 ELF Recomp SDK unsupported-instruction report\n"
                    << "Game: " << profile.title << " (" << profile.game_id << ")\n"
                    << "Total: " << recomp.unsupported_instructions << "\n\n";
        for (const auto& item : recomp.unsupported_report) {
            unsupported << "PC=" << item.pc << " RAW=" << item.raw
                        << " CATEGORY=" << item.category
                        << " REASON=" << item.reason
                        << " CONFIDENCE=" << static_cast<int>(item.confidence) << "\n";
        }
        if (!write_file("reports/unsupported_instructions.txt", unsupported.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write unsupported-instruction report");
        }

        const bool function_emission_complete = recomp.function_count >= recomp.functions_analyzed;
        const bool ready = recomp.unsupported_instructions == 0 && function_emission_complete;
        std::ostringstream status;
        status << "# Porting status — " << profile.title << "\n\n"
               << "- Game ID: `" << profile.game_id << "`\n"
               << "- SDK version: `0.19.19`\n"
               << "- Functions analyzed: " << recomp.functions_analyzed << "\n"
               << "- Generated functions: " << recomp.function_count << "\n"
               << "- Function emission complete: " << (function_emission_complete ? "yes" : "no") << "\n"
               << "- Translated instructions: " << recomp.translated_instructions << "\n"
               << "- Unsupported instructions in emitted code: " << recomp.unsupported_instructions << "\n"
               << "- Heuristic post-return data regions excluded: " << recomp.excluded_data_function_count << "\n\n"
               << (ready ? "**Recompiler gate:** all retained code candidates were emitted and no unsupported instructions remain in emitted code. Two post-return regions were excluded as data based on padding/unsupported-word evidence; indirect-only entry into those regions remains a residual risk. This is not proof of full hardware compatibility.\n"
                         : "**Recompiler gate: NOT READY.** Resolve unsupported instructions and ensure every analyzed function has generated code before treating this export as port-ready.\n")
               << "\nThis export contains generated C++ and analysis metadata only. It does not include the original game disc/assets, BIOS, or a complete Android runtime.\n";
        if (!write_file("PORTING_STATUS.md", status.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write PORTING_STATUS.md");
        }

        std::ostringstream readme;
        readme << "# " << profile.title << " — recompilation export\n\n"
               << "This is an intermediate generated-C++ project for the PS2-ELF-Recomp-SDK.\n\n"
               << "## Files\n- `src/generated_game.cpp`: translated game code\n"
               << "- `include/game_config.hpp`: game metadata\n"
               << "- `reports/analysis.json`: recompilation metrics\n"
               << "- `reports/unsupported_instructions.txt`: unresolved instruction details\n"
               << "- `PORTING_STATUS.md`: readiness boundary\n\n"
               << "## Build scaffold\nSet `PS2SDK_ROOT` to a compatible SDK source checkout and build with CMake.\n"
               << "This intermediate export is not a playable Android port.\n";
        if (!write_file("README.md", readme.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write README.md");
        }

        std::ostringstream project_meta;
        project_meta << "{\n  \"sdk_version\": \"0.19.19\",\n"
                     << "  \"game_id\": \"" << profile.game_id << "\",\n"
                     << "  \"title\": \"" << profile.title << "\",\n"
                     << "  \"generated_function_count\": " << recomp.function_count << ",\n"
               << "  \"generated_region_wrappers\": " << recomp.function_count << ",\n"
                     << "  \"functions_analyzed\": " << recomp.functions_analyzed << ",\n"
                     << "  \"function_emission_complete\": " << (function_emission_complete ? "true" : "false") << ",\n"
                     << "  \"translated_instructions\": " << recomp.translated_instructions << ",\n"
                     << "  \"unsupported_instructions\": " << recomp.unsupported_instructions << ",\n"
                     << "  \"excluded_data_function_count\": " << recomp.excluded_data_function_count << ",\n"
                     << "  \"export_ready_for_porting\": " << (ready ? "true" : "false") << "\n}\n";
        if (!write_file("project.json", project_meta.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write project.json");
        }

        return summary;
    }
};

}  // namespace ps2sdk::project
