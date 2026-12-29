#include <jni.h>

#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/logger.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/profiler/perf_metrics.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"
#include "ps2sdk/vu/vector_unit.hpp"
#include "ps2sdk/vulkan/vk_probe.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <tuple>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr std::size_t kHeadProbeBytes = 0x10000;               // Covers raw 2352/2448-byte BIN PVD at sector 16
constexpr std::size_t kMaxElfReadBytes = 128u * 1024u * 1024u; // 128 MB safety cap

std::string FromJString(JNIEnv* env, jstring jstr) {
    if (!jstr) return {};
    const char* chars = env->GetStringUTFChars(jstr, nullptr);
    if (!chars) return {};
    std::string out(chars);
    env->ReleaseStringUTFChars(jstr, chars);
    return out;
}

std::string Trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::vector<ps2sdk::u8> ReadFileHead(const std::string& path, std::size_t max_bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::vector<ps2sdk::u8> buf(max_bytes, 0);
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(max_bytes));
    const auto got = in.gcount();
    buf.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
    return buf;
}

std::vector<ps2sdk::u8> ReadElfBytesSafe(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto sz = in.tellg();
    if (sz <= 0 || static_cast<std::size_t>(sz) > kMaxElfReadBytes) return {};
    std::vector<ps2sdk::u8> buf(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(buf.data()), sz);
    return buf;
}

void AppendLe32(std::vector<ps2sdk::u8>& buf, ps2sdk::u32 v) {
    buf.push_back(static_cast<ps2sdk::u8>(v & 0xFF));
    buf.push_back(static_cast<ps2sdk::u8>((v >> 8) & 0xFF));
    buf.push_back(static_cast<ps2sdk::u8>((v >> 16) & 0xFF));
    buf.push_back(static_cast<ps2sdk::u8>((v >> 24) & 0xFF));
}

void WriteLe16At(std::vector<ps2sdk::u8>& buf, std::size_t off, ps2sdk::u16 v) {
    buf[off + 0] = static_cast<ps2sdk::u8>(v & 0xFF);
    buf[off + 1] = static_cast<ps2sdk::u8>((v >> 8) & 0xFF);
}

void WriteLe32At(std::vector<ps2sdk::u8>& buf, std::size_t off, ps2sdk::u32 v) {
    buf[off + 0] = static_cast<ps2sdk::u8>(v & 0xFF);
    buf[off + 1] = static_cast<ps2sdk::u8>((v >> 8) & 0xFF);
    buf[off + 2] = static_cast<ps2sdk::u8>((v >> 16) & 0xFF);
    buf[off + 3] = static_cast<ps2sdk::u8>((v >> 24) & 0xFF);
}

std::vector<ps2sdk::u8> BuildDemoPs2Elf() {
    using namespace ps2sdk::elf;
    std::vector<ps2sdk::u8> buf(kElf32EhdrSize, 0);
    buf[EI_MAG0] = ELFMAG0;
    buf[EI_MAG1] = ELFMAG1;
    buf[EI_MAG2] = ELFMAG2;
    buf[EI_MAG3] = ELFMAG3;
    buf[EI_CLASS] = ELFCLASS32;
    buf[EI_DATA] = ELFDATA2LSB;
    buf[EI_VERSION] = EV_CURRENT;

    const std::vector<ps2sdk::u32> code = {
        0x2408002Au,  // addiu $t0, $zero, 42
        0x25090008u,  // addiu $t1, $t0, 8
        0x0C040005u,  // jal 0x00100014
        0x00000000u,  // nop
        0x10000001u,  // beq $zero, $zero, 0x00100018
        0x03E00008u,  // jr $ra
        0x00000000u,  // nop
    };
    const ps2sdk::u32 phoff = static_cast<ps2sdk::u32>(buf.size());
    const ps2sdk::u32 text_off = phoff + static_cast<ps2sdk::u32>(kElf32PhdrSize);
    const ps2sdk::u32 text_size = static_cast<ps2sdk::u32>(code.size() * 4);
    const ps2sdk::u32 vaddr = 0x00100000u;

    AppendLe32(buf, PT_LOAD);
    AppendLe32(buf, text_off);
    AppendLe32(buf, vaddr);
    AppendLe32(buf, vaddr);
    AppendLe32(buf, text_size);
    AppendLe32(buf, text_size);
    AppendLe32(buf, PF_R | PF_X);
    AppendLe32(buf, 0x10);
    for (auto w : code) AppendLe32(buf, w);

    WriteLe16At(buf, 16, ET_EXEC);
    WriteLe16At(buf, 18, EM_MIPS);
    WriteLe32At(buf, 20, EV_CURRENT);
    WriteLe32At(buf, 24, vaddr);
    WriteLe32At(buf, 28, phoff);
    WriteLe32At(buf, 36, EF_MIPS_ARCH_3 | EF_MIPS_MACH_5900);
    WriteLe16At(buf, 40, static_cast<ps2sdk::u16>(kElf32EhdrSize));
    WriteLe16At(buf, 42, static_cast<ps2sdk::u16>(kElf32PhdrSize));
    WriteLe16At(buf, 44, 1);
    return buf;
}

std::string FormatDisassembly(const std::vector<ps2sdk::u8>& bytes, const ps2sdk::elf::ElfAnalysisResult& info) {
    std::ostringstream oss;
    oss << "=== MIPS R5900 Disassembly ===\n";
    std::size_t shown = 0;
    constexpr std::size_t kMaxLines = 300;
    for (const auto& reg : info.executable_regions) {
        oss << "\n; Region " << reg.source_name << " (" << reg.instruction_count << " insns)\n";
        const auto insns = ps2sdk::elf::ElfAnalyzer::ExtractInstructions(bytes, reg);
        if (!insns.Ok()) continue;
        for (const auto& iw : insns.Value()) {
            if (++shown > kMaxLines) {
                oss << "; ... [preview capped at " << kMaxLines << " lines]\n";
                return oss.str();
            }
            const auto d = ps2sdk::mips::R5900Decoder::Decode(iw.vaddr, iw.raw);
            oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << iw.vaddr
                << "  " << std::setw(8) << iw.raw << std::dec
                << "  " << ps2sdk::mips::R5900Decoder::Disassemble(d);
            if (!d.is_supported) {
                oss << "  ; UNSUPPORTED: " << (d.note.empty() ? "decoder/codegen fallback" : d.note);
            }
            oss << "\n";
        }
    }
    return oss.str();
}

std::string FormatUnsupported(const ps2sdk::recompiler::RecompileOutput& recomp) {
    std::ostringstream oss;
    oss << "=== Unsupported R5900 Instruction Report ===\n"
        << "Translated:            " << recomp.translated_instructions << "\n"
        << "Unsupported:           " << recomp.unsupported_instructions << "\n"
        << "  Confirmed code:      " << recomp.confirmed_unsupported << "\n"
        << "  Probable code:       " << recomp.probable_unsupported << "\n"
        << "  Unknown region:      " << recomp.unknown_unsupported << "\n"
        << "Excluded data regions: " << recomp.excluded_data_regions
        << " (" << recomp.excluded_data_bytes << " bytes)\n\n";
    if (recomp.unsupported_report.empty()) {
        oss << "All instructions in this ELF were decoded/translated with zero traps.\n";
        return oss.str();
    }
    std::map<std::pair<ps2sdk::u32, std::string>, std::size_t> frequency;
    for (const auto& item : recomp.unsupported_report) {
        ++frequency[{item.raw, item.reason}];
    }
    oss << "Unique unsupported encodings/reasons: " << frequency.size() << "\n";
    std::vector<std::pair<std::pair<ps2sdk::u32, std::string>, std::size_t>> ranked(
        frequency.begin(), frequency.end());
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second > b.second;
        return a.first.first < b.first.first;
    });
    oss << "Most frequent unsupported encodings:\n";
    const std::size_t summary_limit = std::min<std::size_t>(ranked.size(), 20);
    for (std::size_t i = 0; i < summary_limit; ++i) {
        oss << "  raw=0x" << std::hex << std::setw(8) << std::setfill('0') << ranked[i].first.first
            << std::dec << " count=" << ranked[i].second << " — " << ranked[i].first.second << "\n";
    }
    oss << "\nFirst unsupported addresses:\n";
    const std::size_t limit = std::min<std::size_t>(recomp.unsupported_report.size(), 250);
    for (std::size_t i = 0; i < limit; ++i) {
        const auto& u = recomp.unsupported_report[i];
        oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << u.pc
            << " raw=0x" << std::setw(8) << u.raw << std::dec
            << " op=0x" << std::hex << std::setw(2) << static_cast<int>(u.primary_opcode) << std::dec << " [" << u.category << "]  " << u.reason << "\n";
    }
    if (recomp.unsupported_report.size() > limit) {
        oss << "... +" << (recomp.unsupported_report.size() - limit) << " more.\n";
    }
    return oss.str();
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeGetSdkVersion(JNIEnv* env, jobject /* thiz */) {
    ps2sdk::Logger::Instance().Info("android-jni", "JNI bridge ready v0.6.6 (ARM64 + R5900 + PS2 runtime)");
    return env->NewStringUTF("0.6.6 (arm64-v8a)");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeGetGpuBadge(JNIEnv* env, jobject /* thiz */) {
    const std::string report = ps2sdk::vulkan::ProbeVulkanCapabilities();
    std::string gpu_name;
    std::string api_ver;
    std::istringstream iss(report);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.rfind("GPU Name:", 0) == 0) {
            gpu_name = Trim(line.substr(9));
        } else if (line.rfind("Vulkan API:", 0) == 0) {
            api_ver = Trim(line.substr(11));
        }
    }
    if (!gpu_name.empty()) {
        const auto dot2 = api_ver.find('.', api_ver.find('.') + 1);
        const std::string short_api = (dot2 != std::string::npos) ? api_ver.substr(0, dot2) : api_ver;
        std::string badge = gpu_name;
        if (!short_api.empty()) badge += " • Vulkan " + short_api;
        return env->NewStringUTF(badge.c_str());
    }
    return env->NewStringUTF("ARM64 • Vulkan probe unavailable");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeProbeVulkanAndPerf(JNIEnv* env, jobject /* thiz */) {
    ps2sdk::profiler::FrameMetricsTracker tracker;
    for (int i = 0; i < 120; ++i) tracker.RecordFrameMs(i == 119 ? 24.5 : 16.6);
    const auto s = tracker.Compute(32ull * 1024ull * 1024ull, 0, false);

    std::ostringstream oss;
    oss << ps2sdk::vulkan::ProbeVulkanCapabilities() << "\n"
        << "=== Profiler Telemetry (Synthetic Baseline) ===\n"
        << "Average FPS:      " << s.average_fps << "\n"
        << "1% Low FPS:       " << s.one_percent_low_fps << "\n"
        << "Avg Frame Time:   " << s.avg_frame_ms << " ms\n"
        << "EE Main RAM:      " << (s.ram_bytes / (1024 * 1024)) << " MB\n"
        << "Audio Underruns:  " << s.audio_underruns << "\n";
    return env->NewStringUTF(oss.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeExportCpp(JNIEnv* env, jobject /* thiz */, jstring jpath) {
    const std::string path = FromJString(env, jpath);
    if (path.empty()) {
        const auto bytes = BuildDemoPs2Elf();
        const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, "demo_cleanroom.elf");
        if (!analysis.Ok()) return env->NewStringUTF("Error: Demo ELF analysis failed.");
        const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(bytes, analysis.Value());
        if (!recomp.Ok()) return env->NewStringUTF("Error: Demo recompile failed.");
        return env->NewStringUTF(recomp.Value().cpp_source.c_str());
    }

    const auto head = ReadFileHead(path, kHeadProbeBytes);
    if (head.empty()) return env->NewStringUTF("Error: Unable to read file header.");
    const auto kind = ps2sdk::elf::ClassifyBinaryFile(head);
    if (kind != ps2sdk::elf::BinaryFileKind::Elf32) {
        return env->NewStringUTF("Error: Select a PS2 ELF32 or extract BOOT2 from an ISO/BIN disc image before exporting C++20.");
    }

    const auto bytes = ReadElfBytesSafe(path);
    if (bytes.empty()) {
        return env->NewStringUTF("Error: ELF file could not be read or exceeds 128 MB limit.");
    }
    const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, path);
    if (!analysis.Ok()) {
        return env->NewStringUTF(("Error: " + analysis.GetError().message).c_str());
    }
    const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(bytes, analysis.Value());
    if (!recomp.Ok()) {
        return env->NewStringUTF(("Error: " + recomp.GetError().message).c_str());
    }
    return env->NewStringUTF(recomp.Value().cpp_source.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeInspectTab(JNIEnv* env, jobject /* thiz */, jstring jpath, jint tab) {
    const std::string path = FromJString(env, jpath);

    if (path.empty()) {
        const auto bytes = BuildDemoPs2Elf();
        const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, "demo_cleanroom.elf");
        if (!analysis.Ok()) return env->NewStringUTF("Demo ELF analysis failed.");
        if (tab == 0) {
            ps2sdk::ee::EeRuntime ee;
            ee.StepInterpreter(0x00100000u, 0x2408002Au);
            ps2sdk::vu::VectorUnit vu0(0, 4096, 4096);
            vu0.SetVf(1, {1.f, 2.f, 3.f, 4.f});
            vu0.SetVf(2, {5.f, 6.f, 7.f, 8.f});
            vu0.VAdd(3, 1, 2);
            std::ostringstream oss;
            oss << analysis.Value().FormatTextReport()
                << "\n=== Runtime Self-Check ===\n"
                << "EE Interpreter ($t0): " << ee.GetGprU32(8) << "\n"
                << "VU0 VADD VF3:         (" << vu0.GetVf(3).x << ", " << vu0.GetVf(3).y
                << ", " << vu0.GetVf(3).z << ", " << vu0.GetVf(3).w << ")\n";
            return env->NewStringUTF(oss.str().c_str());
        }
        if (tab == 1) return env->NewStringUTF(FormatDisassembly(bytes, analysis.Value()).c_str());
        if (tab == 2 || tab == 3) {
            const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(bytes, analysis.Value());
            if (!recomp.Ok()) return env->NewStringUTF("Demo recompile failed.");
            return env->NewStringUTF(tab == 2 ? recomp.Value().cpp_source.c_str()
                                              : FormatUnsupported(recomp.Value()).c_str());
        }
        return env->NewStringUTF(ps2sdk::vulkan::ProbeVulkanCapabilities().c_str());
    }

    // ONLY read the first ~32 KB to classify! Never load multi-GB ISOs into RAM.
    const auto head = ReadFileHead(path, kHeadProbeBytes);
    if (head.empty()) {
        return env->NewStringUTF("Error: Unable to read file header.");
    }

    const auto kind = ps2sdk::elf::ClassifyBinaryFile(head);
    if (kind == ps2sdk::elf::BinaryFileKind::Iso9660) {
        ps2sdk::cdvd::Iso9660Extractor iso;
        const auto cnf = iso.ReadSystemCnf(path);
        const auto entries = iso.ListEntries(path);
        std::ostringstream oss;
        oss << "=== ISO9660 Disc Analysis (Zero-Copy Streaming) ===\n";
        if (cnf.Ok()) {
            oss << "SYSTEM.CNF BOOT2: " << cnf.Value().boot2_raw << "\n"
                << "Normalized ELF:   " << cnf.Value().boot2_path << "\n"
                << "VMODE / VER:      " << cnf.Value().vmode << " / " << cnf.Value().version << "\n"
                << "\nTap \"Extract BOOT2 ELF\" to extract and decompile the main game executable.\n";
        } else {
            oss << "SYSTEM.CNF:       (not found or unreadable)\n";
        }
        if (entries.Ok()) {
            oss << "\nRecursive Entries (" << entries.Value().size() << "):\n";
            const std::size_t limit = std::min<std::size_t>(entries.Value().size(), 120);
            for (std::size_t i = 0; i < limit; ++i) {
                const auto& e = entries.Value()[i];
                oss << (e.is_directory ? "  [DIR]  " : "  [FILE] ") << e.path
                    << " (" << e.size_bytes << " B)\n";
            }
            if (entries.Value().size() > limit) {
                oss << "  ... +" << (entries.Value().size() - limit) << " more entries\n";
            }
        }
        return env->NewStringUTF(oss.str().c_str());
    }

    if (kind != ps2sdk::elf::BinaryFileKind::Elf32) {
        std::string msg = "File classified as " + std::string(ps2sdk::elf::BinaryFileKindToString(kind)) +
                          " (select a PS2 ELF32 or ISO9660 image).";
        return env->NewStringUTF(msg.c_str());
    }

    // Confirmed ELF32 — safe to read into memory (capped at 128 MB)
    const auto bytes = ReadElfBytesSafe(path);
    if (bytes.empty()) {
        return env->NewStringUTF("Error: ELF file could not be read or exceeds 128 MB limit.");
    }

    const auto analysis = ps2sdk::elf::ElfAnalyzer::AnalyzeBuffer(bytes, path);
    if (!analysis.Ok()) {
        return env->NewStringUTF(("ELF Error: " + analysis.GetError().message).c_str());
    }

    if (tab == 0) return env->NewStringUTF(analysis.Value().FormatTextReport().c_str());
    if (tab == 1) return env->NewStringUTF(FormatDisassembly(bytes, analysis.Value()).c_str());
    if (tab == 2 || tab == 3) {
        const auto recomp = ps2sdk::recompiler::StaticRecompiler::RecompileBuffer(bytes, analysis.Value());
        if (!recomp.Ok()) return env->NewStringUTF(("Recompile Error: " + recomp.GetError().message).c_str());
        if (tab == 2) {
            constexpr std::size_t kMaxPreview = 24000;
            const auto& src = recomp.Value().cpp_source;
            if (src.size() > kMaxPreview) {
                return env->NewStringUTF((src.substr(0, kMaxPreview) + "\n// ... preview capped at 24 KB; tap \"Save .cpp\" for full export (" + std::to_string(src.size()) + " bytes)").c_str());
            }
            return env->NewStringUTF(src.c_str());
        }
        return env->NewStringUTF(FormatUnsupported(recomp.Value()).c_str());
    }
    return env->NewStringUTF(ps2sdk::vulkan::ProbeVulkanCapabilities().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeExtractBootElf(JNIEnv* env, jobject /* thiz */, jstring jiso, jstring jout) {
    const std::string iso_path = FromJString(env, jiso);
    const std::string out_path = FromJString(env, jout);
    ps2sdk::cdvd::Iso9660Extractor iso;
    const auto cnf = iso.ReadSystemCnf(iso_path);
    if (!cnf.Ok() || cnf.Value().boot2_path.empty()) {
        return env->NewStringUTF("Error: SYSTEM.CNF / BOOT2 entry not found in ISO/BIN disc image.");
    }
    const auto elf_bytes = iso.ExtractFile(iso_path, cnf.Value().boot2_path);
    if (!elf_bytes.Ok()) {
        return env->NewStringUTF(("Error extracting BOOT2 ELF: " + elf_bytes.GetError().message).c_str());
    }
    std::ofstream out(out_path, std::ios::binary);
    if (!out) {
        return env->NewStringUTF("Error: Unable to write extracted ELF to cache.");
    }
    out.write(reinterpret_cast<const char*>(elf_bytes.Value().data()),
              static_cast<std::streamsize>(elf_bytes.Value().size()));
    return env->NewStringUTF(out_path.c_str());
}
