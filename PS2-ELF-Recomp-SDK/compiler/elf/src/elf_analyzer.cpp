#include "ps2sdk/elf/elf_analyzer.hpp"

#include "ps2sdk/logger.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace ps2sdk::elf {

namespace {

void AddDiag(std::vector<Diagnostic>& diags, DiagnosticSeverity sev, std::string code, std::string msg) {
    diags.push_back(Diagnostic{sev, std::move(code), std::move(msg)});
}

std::string Hex32(u32 v) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return oss.str();
}

std::string ReadCString(std::span<const u8> data, u32 table_offset, u32 table_size, u32 str_offset) {
    if (str_offset >= table_size) {
        return {};
    }
    const std::size_t start = static_cast<std::size_t>(table_offset) + str_offset;
    const std::size_t limit = std::min<std::size_t>(
        data.size(), static_cast<std::size_t>(table_offset) + table_size);
    if (start >= limit) {
        return {};
    }
    std::size_t end = start;
    while (end < limit && data[end] != 0) {
        ++end;
    }
    return std::string(reinterpret_cast<const char*>(data.data() + start), end - start);
}

bool RangeInBounds(std::size_t total, u64 offset, u64 size) noexcept {
    return offset <= total && size <= (total - offset);
}

std::string SegmentTypeName(u32 type) {
    switch (type) {
        case PT_NULL:    return "NULL";
        case PT_LOAD:    return "LOAD";
        case PT_DYNAMIC: return "DYNAMIC";
        case PT_INTERP:  return "INTERP";
        case PT_NOTE:    return "NOTE";
        case PT_PHDR:    return "PHDR";
        default:         return "OTHER(" + std::to_string(type) + ")";
    }
}

std::string SegmentFlagsString(u32 flags) {
    std::string out;
    out += (flags & PF_R) ? 'R' : '-';
    out += (flags & PF_W) ? 'W' : '-';
    out += (flags & PF_X) ? 'X' : '-';
    return out;
}

}  // namespace

std::size_t ElfAnalysisResult::ErrorCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& d) { return d.severity == DiagnosticSeverity::Error; }));
}

std::size_t ElfAnalysisResult::WarningCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& d) { return d.severity == DiagnosticSeverity::Warning; }));
}

std::string ElfAnalysisResult::FormatTextReport() const {
    std::ostringstream oss;
    oss << "=== PS2 ELF32 Analysis Report ===\n";
    oss << "Source: " << source_path << " (" << file_size_bytes << " bytes)\n";
    oss << "Valid PS2 ELF32: " << (valid_ps2_elf ? "YES" : "NO") << "\n";
    oss << "Entry Point: " << Hex32(header.entry) << "\n";
    oss << "Machine: " << header.machine
        << " | Type: " << header.type
        << " | Flags: " << Hex32(header.flags) << "\n";
    oss << "Program Segments: " << segments.size() << "\n";
    for (const auto& seg : segments) {
        oss << "  [" << seg.index << "] " << std::setw(8) << std::left << SegmentTypeName(seg.type)
            << std::right << " vaddr=" << Hex32(seg.vaddr)
            << " off=" << Hex32(seg.offset)
            << " filesz=" << seg.filesz
            << " memsz=" << seg.memsz
            << " flags=" << SegmentFlagsString(seg.flags) << "\n";
    }
    oss << "Sections: " << sections.size() << "\n";
    for (const auto& sec : sections) {
        oss << "  [" << sec.index << "] " << (sec.name.empty() ? "<unnamed>" : sec.name)
            << " addr=" << Hex32(sec.addr)
            << " off=" << Hex32(sec.offset)
            << " size=" << sec.size << "\n";
    }
    oss << "Executable Regions: " << executable_regions.size() << "\n";
    for (const auto& reg : executable_regions) {
        oss << "  " << reg.source_name
            << " [" << Hex32(reg.start_vaddr) << ", " << Hex32(reg.end_vaddr) << ")"
            << " insns=" << reg.instruction_count << "\n";
    }
    oss << "Symbols: " << symbols.size()
        << " | Relocations: " << relocations.size()
        << " | Function Candidates: " << function_candidates.size()
        << " | Branch Targets: " << branch_targets.size() << "\n";
    oss << "Diagnostics: " << ErrorCount() << " errors, " << WarningCount() << " warnings\n";
    for (const auto& d : diagnostics) {
        const char* sev = (d.severity == DiagnosticSeverity::Error) ? "ERROR"
                        : (d.severity == DiagnosticSeverity::Warning) ? "WARN" : "INFO";
        oss << "  [" << sev << "] " << d.code << ": " << d.message << "\n";
    }
    return oss.str();
}

std::string ElfAnalysisResult::FormatJsonReport() const {
    std::ostringstream oss;
    oss << "{\n";
    oss << "  \"source\": \"" << Logger::EscapeJson(source_path) << "\",\n";
    oss << "  \"file_size_bytes\": " << file_size_bytes << ",\n";
    oss << "  \"valid_ps2_elf\": " << (valid_ps2_elf ? "true" : "false") << ",\n";
    oss << "  \"entry_point\": \"" << Hex32(header.entry) << "\",\n";
    oss << "  \"machine\": " << header.machine << ",\n";
    oss << "  \"type\": " << header.type << ",\n";
    oss << "  \"flags\": \"" << Hex32(header.flags) << "\",\n";
    oss << "  \"counts\": {\n";
    oss << "    \"segments\": " << segments.size() << ",\n";
    oss << "    \"sections\": " << sections.size() << ",\n";
    oss << "    \"symbols\": " << symbols.size() << ",\n";
    oss << "    \"relocations\": " << relocations.size() << ",\n";
    oss << "    \"executable_regions\": " << executable_regions.size() << ",\n";
    oss << "    \"function_candidates\": " << function_candidates.size() << ",\n";
    oss << "    \"branch_targets\": " << branch_targets.size() << ",\n";
    oss << "    \"errors\": " << ErrorCount() << ",\n";
    oss << "    \"warnings\": " << WarningCount() << "\n";
    oss << "  },\n";
    oss << "  \"executable_regions\": [\n";
    for (std::size_t i = 0; i < executable_regions.size(); ++i) {
        const auto& r = executable_regions[i];
        oss << "    {\"name\":\"" << Logger::EscapeJson(r.source_name)
            << "\",\"start\":\"" << Hex32(r.start_vaddr)
            << "\",\"end\":\"" << Hex32(r.end_vaddr)
            << "\",\"instructions\":" << r.instruction_count << "}"
            << (i + 1 < executable_regions.size() ? "," : "") << "\n";
    }
    oss << "  ],\n";
    oss << "  \"diagnostics\": [\n";
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        const auto& d = diagnostics[i];
        const char* sev = (d.severity == DiagnosticSeverity::Error) ? "ERROR"
                        : (d.severity == DiagnosticSeverity::Warning) ? "WARN" : "INFO";
        oss << "    {\"severity\":\"" << sev
            << "\",\"code\":\"" << Logger::EscapeJson(d.code)
            << "\",\"message\":\"" << Logger::EscapeJson(d.message) << "\"}"
            << (i + 1 < diagnostics.size() ? "," : "") << "\n";
    }
    oss << "  ]\n";
    oss << "}\n";
    return oss.str();
}

bool ElfAnalyzer::IsValidMipsExecutableAddress(
    const ElfAnalysisResult& analysis,
    GuestAddress vaddr) noexcept {
    for (const auto& reg : analysis.executable_regions) {
        if (vaddr >= reg.start_vaddr && vaddr < reg.end_vaddr) {
            return true;
        }
    }
    return false;
}

Result<std::vector<InstructionWord>> ElfAnalyzer::ExtractInstructions(
    std::span<const u8> data,
    const ExecutableRegion& region) {
    if (!IsAligned(region.start_vaddr, 4)) {
        return Result<std::vector<InstructionWord>>::Err(
            ErrorCode::ValidationFailed,
            "Executable region start address is not 4-byte aligned: " + Hex32(region.start_vaddr),
            region.source_name);
    }
    if (!RangeInBounds(data.size(), region.file_offset, region.file_size)) {
        return Result<std::vector<InstructionWord>>::Err(
            ErrorCode::OutOfBounds,
            "Executable region exceeds file bounds",
            region.source_name);
    }

    const std::size_t count = region.file_size / 4;
    std::vector<InstructionWord> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        u32 word = 0;
        const std::size_t off = static_cast<std::size_t>(region.file_offset) + i * 4;
        if (!ReadLe32(data, off, word)) {
            return Result<std::vector<InstructionWord>>::Err(
                ErrorCode::OutOfBounds, "Failed reading instruction word", region.source_name);
        }
        out.push_back(InstructionWord{region.start_vaddr + static_cast<u32>(i * 4), word});
    }
    return out;
}

Result<ElfAnalysisResult> ElfAnalyzer::AnalyzeFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return Result<ElfAnalysisResult>::Err(
            ErrorCode::IoError, "Unable to open file for reading", path.string());
    }
    const std::streamsize size = file.tellg();
    if (size < 0) {
        return Result<ElfAnalysisResult>::Err(
            ErrorCode::IoError, "Unable to determine file size", path.string());
    }
    std::vector<u8> buffer(static_cast<std::size_t>(size));
    file.seekg(0, std::ios::beg);
    if (size > 0 && !file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        return Result<ElfAnalysisResult>::Err(
            ErrorCode::IoError, "Failed reading file contents", path.string());
    }
    return AnalyzeBuffer(buffer, path.string());
}

Result<ElfAnalysisResult> ElfAnalyzer::AnalyzeBuffer(
    std::span<const u8> data,
    std::string source_name) {
    ElfAnalysisResult result;
    result.source_path = std::move(source_name);
    result.file_size_bytes = data.size();

    if (data.size() < kElf32EhdrSize) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_TRUNCATED_HEADER",
                "File smaller than minimum ELF32 header size (52 bytes)");
        return result;
    }

    // 1. Validate magic
    if (data[EI_MAG0] != ELFMAG0 || data[EI_MAG1] != ELFMAG1 ||
        data[EI_MAG2] != ELFMAG2 || data[EI_MAG3] != ELFMAG3) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_BAD_MAGIC",
                "Invalid ELF magic bytes (expected 7F 45 4C 46)");
        return result;
    }

    auto& h = result.header;
    h.ei_class = data[EI_CLASS];
    h.ei_data = data[EI_DATA];
    h.ei_version = data[EI_VERSION];

    if (h.ei_class != ELFCLASS32) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_UNSUPPORTED_CLASS",
                "Expected ELF32 (EI_CLASS=1) for PlayStation 2 executable");
        return result;
    }
    if (h.ei_data != ELFDATA2LSB) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_UNSUPPORTED_ENDIAN",
                "Expected little-endian (EI_DATA=1) for PlayStation 2 executable");
        return result;
    }
    if (h.ei_version != EV_CURRENT) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_VERSION_MISMATCH",
                "ELF identification version is not EV_CURRENT (1)");
    }

    // 2. Parse ELF32 header fields
    u32 entry_raw = 0;
    ReadLe16(data, 16, h.type);
    ReadLe16(data, 18, h.machine);
    ReadLe32(data, 20, h.version);
    ReadLe32(data, 24, entry_raw);
    h.entry = entry_raw;
    ReadLe32(data, 28, h.phoff);
    ReadLe32(data, 32, h.shoff);
    ReadLe32(data, 36, h.flags);
    ReadLe16(data, 40, h.ehsize);
    ReadLe16(data, 42, h.phentsize);
    ReadLe16(data, 44, h.phnum);
    ReadLe16(data, 46, h.shentsize);
    ReadLe16(data, 48, h.shnum);
    ReadLe16(data, 50, h.shstrndx);

    if (h.machine != EM_MIPS) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_NOT_MIPS",
                "ELF machine is not EM_MIPS (8)");
    }
    if (h.type != ET_EXEC) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_NOT_ET_EXEC",
                "ELF type is not ET_EXEC (2); relocatable or shared objects are not directly runnable");
    }
    if (h.entry == 0) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_ZERO_ENTRY",
                "ELF entry point is 0x00000000");
    } else if (!IsAligned(h.entry, 4)) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_UNALIGNED_ENTRY",
                "MIPS entry point is not 4-byte aligned: " + Hex32(h.entry));
    }

    // 3. Parse Program Headers (Segments)
    if (h.phnum > 0) {
        if (h.phentsize < kElf32PhdrSize) {
            AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_BAD_PHENTSIZE",
                    "Program header entry size smaller than 32 bytes");
        } else {
            const u64 table_bytes = static_cast<u64>(h.phnum) * h.phentsize;
            if (!RangeInBounds(data.size(), h.phoff, table_bytes)) {
                AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_PHDR_OOB",
                        "Program header table exceeds file size");
            } else {
                result.segments.reserve(h.phnum);
                for (u16 i = 0; i < h.phnum; ++i) {
                    const std::size_t off = static_cast<std::size_t>(h.phoff) +
                                            static_cast<std::size_t>(i) * h.phentsize;
                    ProgramSegment seg;
                    seg.index = i;
                    ReadLe32(data, off + 0, seg.type);
                    ReadLe32(data, off + 4, seg.offset);
                    ReadLe32(data, off + 8, seg.vaddr);
                    ReadLe32(data, off + 12, seg.paddr);
                    ReadLe32(data, off + 16, seg.filesz);
                    ReadLe32(data, off + 20, seg.memsz);
                    ReadLe32(data, off + 24, seg.flags);
                    ReadLe32(data, off + 28, seg.align);

                    if (seg.filesz > 0 && !RangeInBounds(data.size(), seg.offset, seg.filesz)) {
                        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_SEG_OOB",
                                "Program segment " + std::to_string(i) + " exceeds file size");
                    }
                    if (seg.memsz < seg.filesz) {
                        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_SEG_SIZE_MISMATCH",
                                "Program segment " + std::to_string(i) + " has memsz < filesz");
                    }
                    result.segments.push_back(seg);
                }
            }
        }
    }

    // 4. Parse Section Headers
    if (h.shnum > 0) {
        if (h.shentsize < kElf32ShdrSize) {
            AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_BAD_SHENTSIZE",
                    "Section header entry size smaller than 40 bytes");
        } else {
            const u64 table_bytes = static_cast<u64>(h.shnum) * h.shentsize;
            if (!RangeInBounds(data.size(), h.shoff, table_bytes)) {
                AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_SHDR_OOB",
                        "Section header table exceeds file size");
            } else {
                result.sections.reserve(h.shnum);
                for (u16 i = 0; i < h.shnum; ++i) {
                    const std::size_t off = static_cast<std::size_t>(h.shoff) +
                                            static_cast<std::size_t>(i) * h.shentsize;
                    SectionHeader sec;
                    sec.index = i;
                    ReadLe32(data, off + 0, sec.name_offset);
                    ReadLe32(data, off + 4, sec.type);
                    ReadLe32(data, off + 8, sec.flags);
                    ReadLe32(data, off + 12, sec.addr);
                    ReadLe32(data, off + 16, sec.offset);
                    ReadLe32(data, off + 20, sec.size);
                    ReadLe32(data, off + 24, sec.link);
                    ReadLe32(data, off + 28, sec.info);
                    ReadLe32(data, off + 32, sec.addralign);
                    ReadLe32(data, off + 36, sec.entsize);

                    if (sec.type != SHT_NOBITS && sec.size > 0 &&
                        !RangeInBounds(data.size(), sec.offset, sec.size)) {
                        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_SEC_OOB",
                                "Section " + std::to_string(i) + " exceeds file size");
                    }
                    result.sections.push_back(std::move(sec));
                }

                // Resolve section names via shstrtab
                if (h.shstrndx < result.sections.size()) {
                    const auto& shstr = result.sections[h.shstrndx];
                    if (shstr.type == SHT_STRTAB &&
                        RangeInBounds(data.size(), shstr.offset, shstr.size)) {
                        for (auto& sec : result.sections) {
                            sec.name = ReadCString(data, shstr.offset, shstr.size, sec.name_offset);
                        }
                    } else {
                        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_BAD_SHSTRTAB",
                                "Section header string table is invalid or out of bounds");
                    }
                }
            }
        }
    }

    // 5. Parse Symbol Tables (SHT_SYMTAB / SHT_DYNSYM)
    for (const auto& sec : result.sections) {
        if (sec.type != SHT_SYMTAB && sec.type != SHT_DYNSYM) {
            continue;
        }
        const u32 entsize = sec.entsize >= kElf32SymSize ? sec.entsize : static_cast<u32>(kElf32SymSize);
        if (!RangeInBounds(data.size(), sec.offset, sec.size)) {
            continue;
        }
        const bool has_strtab = sec.link < result.sections.size() &&
                                result.sections[sec.link].type == SHT_STRTAB &&
                                RangeInBounds(data.size(), result.sections[sec.link].offset,
                                              result.sections[sec.link].size);
        const u32 count = sec.size / entsize;
        for (u32 i = 0; i < count; ++i) {
            const std::size_t off = static_cast<std::size_t>(sec.offset) +
                                    static_cast<std::size_t>(i) * entsize;
            u32 name_off = 0;
            u32 value = 0;
            u32 size = 0;
            u16 shndx = 0;
            ReadLe32(data, off + 0, name_off);
            ReadLe32(data, off + 4, value);
            ReadLe32(data, off + 8, size);
            const u8 info = data[off + 12];
            const u8 other = data[off + 13];
            ReadLe16(data, off + 14, shndx);

            ElfSymbol sym;
            sym.index = i;
            if (has_strtab) {
                const auto& strtab = result.sections[sec.link];
                sym.name = ReadCString(data, strtab.offset, strtab.size, name_off);
            }
            sym.value = value;
            sym.size = size;
            sym.info = info;
            sym.other = other;
            sym.shndx = shndx;
            result.symbols.push_back(std::move(sym));
        }
    }

    // 6. Parse Relocations (SHT_REL / SHT_RELA)
    for (const auto& sec : result.sections) {
        if (sec.type != SHT_REL && sec.type != SHT_RELA) {
            continue;
        }
        const bool is_rela = (sec.type == SHT_RELA);
        const std::size_t min_size = is_rela ? kElf32RelaSize : kElf32RelSize;
        const u32 entsize = sec.entsize >= min_size ? sec.entsize : static_cast<u32>(min_size);
        if (!RangeInBounds(data.size(), sec.offset, sec.size)) {
            continue;
        }
        const u32 count = sec.size / entsize;
        for (u32 i = 0; i < count; ++i) {
            const std::size_t off = static_cast<std::size_t>(sec.offset) +
                                    static_cast<std::size_t>(i) * entsize;
            u32 r_offset = 0;
            u32 r_info = 0;
            ReadLe32(data, off + 0, r_offset);
            ReadLe32(data, off + 4, r_info);

            ElfRelocation rel;
            rel.section_index = sec.index;
            rel.offset = r_offset;
            rel.symbol_index = ELF32_R_SYM(r_info);
            rel.type = ELF32_R_TYPE(r_info);
            if (is_rela) {
                u32 addend_raw = 0;
                ReadLe32(data, off + 8, addend_raw);
                rel.addend = static_cast<i32>(addend_raw);
                rel.has_addend = true;
            }
            result.relocations.push_back(rel);
        }
    }

    // 7. ELF-Aware Executable Region Selection (v0.6.5):
    //    Prefer SHF_ALLOC | SHF_EXECINSTR sections FIRST so .rodata/.data/strings/floats
    //    co-located inside a PT_LOAD|PF_X segment are NOT decoded as MIPS instructions.
    for (const auto& sec : result.sections) {
        if (sec.size == 0 || sec.type == SHT_NULL) continue;
        const std::string sec_name = sec.name.empty()
            ? ("section[" + std::to_string(sec.index) + "]")
            : sec.name;
        if (sec.IsAllocated() && sec.IsExecutable() && sec.type != SHT_NOBITS &&
            RangeInBounds(data.size(), sec.offset, sec.size)) {
            ExecutableRegion reg;
            reg.source_name = sec_name;
            reg.start_vaddr = sec.addr;
            reg.end_vaddr = sec.addr + sec.size;
            reg.file_offset = sec.offset;
            reg.file_size = sec.size;
            reg.instruction_count = sec.size / 4;
            reg.confidence = CodeConfidence::ConfirmedCode;
            reg.from_section_header = true;
            result.executable_regions.push_back(std::move(reg));
        } else if (sec.IsAllocated() && !sec.IsExecutable() && sec.type != SHT_NOBITS) {
            ExcludedDataRegion excl;
            excl.source_name = sec_name;
            excl.start_vaddr = sec.addr;
            excl.end_vaddr = sec.addr + sec.size;
            excl.file_offset = sec.offset;
            excl.file_size = sec.size;
            excl.reason = "non-executable allocated section (SHF_EXECINSTR not set)";
            result.excluded_data_bytes += sec.size;
            result.excluded_data_regions.push_back(std::move(excl));
        }
    }
    // Stripped ELF fallback (no SHF_EXECINSTR section headers present): use PT_LOAD|PF_X as ProbableCode
    if (result.executable_regions.empty()) {
        for (const auto& seg : result.segments) {
            if (seg.IsLoadable() && seg.IsExecutable() && seg.filesz > 0 &&
                RangeInBounds(data.size(), seg.offset, seg.filesz)) {
                ExecutableRegion reg;
                reg.source_name = "segment[" + std::to_string(seg.index) + "]";
                reg.start_vaddr = seg.vaddr;
                reg.end_vaddr = seg.vaddr + seg.filesz;
                reg.file_offset = seg.offset;
                reg.file_size = seg.filesz;
                reg.instruction_count = seg.filesz / 4;
                reg.confidence = CodeConfidence::ProbableCode;
                reg.from_section_header = false;
                result.executable_regions.push_back(std::move(reg));
            } else if (seg.IsLoadable() && !seg.IsExecutable() && seg.filesz > 0) {
                ExcludedDataRegion excl;
                excl.source_name = "segment[" + std::to_string(seg.index) + "]";
                excl.start_vaddr = seg.vaddr;
                excl.end_vaddr = seg.vaddr + seg.filesz;
                excl.file_offset = seg.offset;
                excl.file_size = seg.filesz;
                excl.reason = "non-executable PT_LOAD segment (PF_X not set)";
                result.excluded_data_bytes += seg.filesz;
                result.excluded_data_regions.push_back(std::move(excl));
            }
        }
    }

    if (result.executable_regions.empty()) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Warning, "ELF_NO_EXEC_REGION",
                "No executable loadable segment or code section was found");
    } else if (h.entry != 0 && !IsValidMipsExecutableAddress(result, h.entry)) {
        AddDiag(result.diagnostics, DiagnosticSeverity::Error, "ELF_ENTRY_NOT_EXECUTABLE",
                "Entry point " + Hex32(h.entry) + " does not fall inside any executable region");
    }

    // 8. Basic function candidate & branch target discovery (structural M1 pass)
    std::map<GuestAddress, FunctionCandidate> fn_map;
    if (h.entry != 0 && IsAligned(h.entry, 4) && IsValidMipsExecutableAddress(result, h.entry)) {
        fn_map[h.entry] = FunctionCandidate{h.entry, 0, "_start", "entry"};
    }
    for (const auto& sym : result.symbols) {
        if (sym.IsFunction() && sym.value != 0 && IsAligned(sym.value, 4) &&
            IsValidMipsExecutableAddress(result, sym.value)) {
            fn_map[sym.value] = FunctionCandidate{
                sym.value, sym.size, sym.name.empty() ? ("fn_" + Hex32(sym.value)) : sym.name, "symbol"};
        }
    }

    std::set<std::pair<GuestAddress, GuestAddress>> seen_branches;
    for (const auto& reg : result.executable_regions) {
        if (!IsAligned(reg.start_vaddr, 4)) {
            continue;
        }
        const auto insns_res = ExtractInstructions(data, reg);
        if (!insns_res.Ok()) {
            continue;
        }
        for (const auto& insn : insns_res.Value()) {
            const u32 op = insn.raw >> 26;
            if (op == 0x02 || op == 0x03) {  // J / JAL
                const u32 target = ((insn.vaddr + 4) & 0xF0000000u) | ((insn.raw & 0x03FFFFFFu) << 2);
                if (IsValidMipsExecutableAddress(result, target) &&
                    seen_branches.emplace(insn.vaddr, target).second) {
                    result.branch_targets.push_back(
                        BranchTarget{insn.vaddr, target, op == 0x03 ? "JAL" : "J"});
                    if (op == 0x03 && fn_map.find(target) == fn_map.end()) {
                        fn_map[target] = FunctionCandidate{
                            target, 0, "sub_" + Hex32(target), "jal_target"};
                    }
                }
            } else if (op == 0x04 || op == 0x05 || op == 0x06 || op == 0x07) {  // BEQ/BNE/BLEZ/BGTZ
                const i16 imm = static_cast<i16>(insn.raw & 0xFFFFu);
                const i32 offset = static_cast<i32>(imm) << 2;
                const GuestAddress target = static_cast<GuestAddress>(
                    static_cast<i64>(insn.vaddr + 4) + offset);
                if (IsValidMipsExecutableAddress(result, target) &&
                    seen_branches.emplace(insn.vaddr, target).second) {
                    result.branch_targets.push_back(BranchTarget{insn.vaddr, target, "BRANCH"});
                }
            }
        }
    }

    result.function_candidates.reserve(fn_map.size());
    for (auto& [_, fn] : fn_map) {
        result.function_candidates.push_back(std::move(fn));
    }

    result.valid_ps2_elf = (result.ErrorCount() == 0);
    return result;
}

}  // namespace ps2sdk::elf
