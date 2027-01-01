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
              << "target_link_libraries(" << profile.game_id << "_game PRIVATE ps2sdk_ee ps2sdk_common)\n";
        if (!write_file("CMakeLists.txt", cmake.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write CMakeLists.txt");
        }

        std::ostringstream report;
        report << "{\n"
               << "  \"game_id\": \"" << profile.game_id << "\",\n"
               << "  \"sdk_version\": \"0.14.2\",\n"
               << "  \"functions_analyzed\": " << recomp.functions_analyzed << ",\n"
               << "  \"functions_compiled\": " << recomp.function_count << ",\n"
               << "  \"translated_instructions\": " << recomp.translated_instructions << ",\n"
               << "  \"unsupported_instructions\": " << recomp.unsupported_instructions << ",\n"
               << "  \"ir_instructions\": " << recomp.ir_instruction_count << ",\n"
               << "  \"ir_opts_applied\": " << recomp.ir_opts_applied << "\n"
               << "}\n";
        if (!write_file("reports/analysis.json", report.str())) {
            return Result<GeneratedProjectSummary>::Err(ErrorCode::IoError, "Failed to write analysis.json");
        }

        return summary;
    }
};

}  // namespace ps2sdk::project
