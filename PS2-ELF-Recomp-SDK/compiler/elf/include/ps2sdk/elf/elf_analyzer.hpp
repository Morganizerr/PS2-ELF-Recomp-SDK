#pragma once

#include "ps2sdk/elf/elf32_types.hpp"
#include "ps2sdk/result.hpp"
#include "ps2sdk/types.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace ps2sdk::elf {

enum class DiagnosticSeverity {
    Info,
    Warning,
    Error,
};

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    std::string code;
    std::string message;
};

struct ElfHeader {
    u8 ei_class = 0;
    u8 ei_data = 0;
    u8 ei_version = 0;
    u16 type = 0;
    u16 machine = 0;
    u32 version = 0;
    GuestAddress entry = 0;
    u32 phoff = 0;
    u32 shoff = 0;
    u32 flags = 0;
    u16 ehsize = 0;
    u16 phentsize = 0;
    u16 phnum = 0;
    u16 shentsize = 0;
    u16 shnum = 0;
    u16 shstrndx = 0;
};

struct ProgramSegment {
    u32 index = 0;
    u32 type = 0;
    u32 offset = 0;
    GuestAddress vaddr = 0;
    GuestAddress paddr = 0;
    u32 filesz = 0;
    u32 memsz = 0;
    u32 flags = 0;
    u32 align = 0;

    [[nodiscard]] bool IsLoadable() const noexcept { return type == PT_LOAD; }
    [[nodiscard]] bool IsExecutable() const noexcept { return (flags & PF_X) != 0; }
    [[nodiscard]] bool IsWritable() const noexcept { return (flags & PF_W) != 0; }
    [[nodiscard]] bool IsReadable() const noexcept { return (flags & PF_R) != 0; }
};

struct SectionHeader {
    u32 index = 0;
    u32 name_offset = 0;
    std::string name;
    u32 type = 0;
    u32 flags = 0;
    GuestAddress addr = 0;
    u32 offset = 0;
    u32 size = 0;
    u32 link = 0;
    u32 info = 0;
    u32 addralign = 0;
    u32 entsize = 0;

    [[nodiscard]] bool IsExecutable() const noexcept { return (flags & SHF_EXECINSTR) != 0; }
    [[nodiscard]] bool IsAllocated() const noexcept { return (flags & SHF_ALLOC) != 0; }
};

struct ElfSymbol {
    u32 index = 0;
    std::string name;
    GuestAddress value = 0;
    u32 size = 0;
    u8 info = 0;
    u8 other = 0;
    u16 shndx = 0;

    [[nodiscard]] u8 Bind() const noexcept { return ELF32_ST_BIND(info); }
    [[nodiscard]] u8 Type() const noexcept { return ELF32_ST_TYPE(info); }
    [[nodiscard]] bool IsFunction() const noexcept { return Type() == STT_FUNC; }
};

struct ElfRelocation {
    u32 section_index = 0;
    GuestAddress offset = 0;
    u32 symbol_index = 0;
    u8 type = 0;
    i32 addend = 0;
    bool has_addend = false;
};

enum class CodeConfidence : u8 {
    ConfirmedCode = 0,  // SHF_ALLOC | SHF_EXECINSTR section
    ProbableCode = 1,   // PT_LOAD | PF_X fallback (no section headers)
    UnknownRegion = 2,  // Ambiguous / heuristic region
    DataExcluded = 3,   // Non-executable data (.rodata, .data, .sdata, strings, floats)
};

constexpr std::string_view CodeConfidenceToString(CodeConfidence c) noexcept {
    switch (c) {
        case CodeConfidence::ConfirmedCode: return "confirmed_code";
        case CodeConfidence::ProbableCode:  return "probable_code";
        case CodeConfidence::UnknownRegion: return "unknown_region";
        case CodeConfidence::DataExcluded:  return "data_excluded";
    }
    return "unknown_region";
}

struct ExecutableRegion {
    std::string source_name;
    GuestAddress start_vaddr = 0;
    GuestAddress end_vaddr = 0;  // exclusive
    u32 file_offset = 0;
    u32 file_size = 0;
    u32 instruction_count = 0;
    CodeConfidence confidence = CodeConfidence::ConfirmedCode;
    bool from_section_header = false;
};

struct ExcludedDataRegion {
    std::string source_name;
    GuestAddress start_vaddr = 0;
    GuestAddress end_vaddr = 0;
    u32 file_offset = 0;
    u32 file_size = 0;
    std::string reason;
};

struct InstructionWord {
    GuestAddress vaddr = 0;
    u32 raw = 0;
};

struct FunctionCandidate {
    GuestAddress start_vaddr = 0;
    u32 size_bytes = 0;  // 0 if unknown (e.g., inferred solely from JAL/entry)
    std::string name;
    std::string source;  // "entry", "symbol", "jal_target"
};

struct BranchTarget {
    GuestAddress source_vaddr = 0;
    GuestAddress target_vaddr = 0;
    std::string kind;  // "J", "JAL", "BRANCH"
};

struct ElfAnalysisResult {
    std::string source_path;
    std::size_t file_size_bytes = 0;
    ElfHeader header;
    std::vector<ProgramSegment> segments;
    std::vector<SectionHeader> sections;
    std::vector<ElfSymbol> symbols;
    std::vector<ElfRelocation> relocations;
    std::vector<ExecutableRegion> executable_regions;
    std::vector<ExcludedDataRegion> excluded_data_regions;
    std::size_t excluded_data_bytes = 0;
    std::vector<FunctionCandidate> function_candidates;
    std::vector<BranchTarget> branch_targets;
    std::vector<Diagnostic> diagnostics;
    bool valid_ps2_elf = false;

    [[nodiscard]] std::size_t ErrorCount() const noexcept;
    [[nodiscard]] std::size_t WarningCount() const noexcept;
    [[nodiscard]] std::string FormatTextReport() const;
    [[nodiscard]] std::string FormatJsonReport() const;
};

class ElfAnalyzer {
public:
    [[nodiscard]] static Result<ElfAnalysisResult> AnalyzeFile(const std::filesystem::path& path);
    [[nodiscard]] static Result<ElfAnalysisResult> AnalyzeBuffer(
        std::span<const u8> data,
        std::string source_name = "<memory>");

    [[nodiscard]] static Result<std::vector<InstructionWord>> ExtractInstructions(
        std::span<const u8> data,
        const ExecutableRegion& region);

    static bool IsValidMipsExecutableAddress(
        const ElfAnalysisResult& analysis,
        GuestAddress vaddr) noexcept;
};

}  // namespace ps2sdk::elf
