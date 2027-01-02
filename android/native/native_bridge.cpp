#include <jni.h>

#include "ps2sdk/analysis/reachability.hpp"
#include "ps2sdk/cdvd/iso9660_extractor.hpp"
#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/homelab/homelab_session.hpp"
#include "ps2sdk/homelab/homebrew_test_suite.hpp"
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

enum class HeuristicKind {
    LikelyCode,
    LikelyFloat,
    LikelyAscii,
    LikelyMaskOrInt,
};

struct HeuristicTag {
    HeuristicKind kind = HeuristicKind::LikelyCode;
    std::string label;
};

HeuristicTag ClassifyUnsupportedWord(ps2sdk::u32 raw) {
    const unsigned char b0 = static_cast<unsigned char>(raw & 0xFFu);
    const unsigned char b1 = static_cast<unsigned char>((raw >> 8) & 0xFFu);
    const unsigned char b2 = static_cast<unsigned char>((raw >> 16) & 0xFFu);
    const unsigned char b3 = static_cast<unsigned char>((raw >> 24) & 0xFFu);
    auto is_print = [](unsigned char c) { return c >= 0x20u && c <= 0x7Eu; };
    if (is_print(b0) && is_print(b1) && is_print(b2) && is_print(b3)) {
        std::string s;
        s.push_back(static_cast<char>(b0));
        s.push_back(static_cast<char>(b1));
        s.push_back(static_cast<char>(b2));
        s.push_back(static_cast<char>(b3));
        return {HeuristicKind::LikelyAscii, "ascii=\"" + s + "\""};
    }

    const ps2sdk::u32 exp = (raw >> 23) & 0xFFu;
    const ps2sdk::u32 mant = raw & 0x007FFFFFu;
    if (exp >= 0x79u && exp <= 0x8Bu && (mant & 0x0007FFFFu) == 0u) {
        float f = 0.0f;
        std::memcpy(&f, &raw, sizeof(f));
        std::ostringstream fs;
        fs << "float=" << std::setprecision(4) << f << "f";
        return {HeuristicKind::LikelyFloat, fs.str()};
    }

    if ((b0 == b1 && b1 == b2 && b2 == b3) || (raw != 0u && raw <= 0x000000FFu)) {
        return {HeuristicKind::LikelyMaskOrInt, "mask/int"};
    }

    return {HeuristicKind::LikelyCode, "CODE"};
}

void AppendTrapContext(
    std::ostringstream& oss,
    const ps2sdk::analysis::ReachabilityResult& reach,
    ps2sdk::GuestAddress pc) {
    for (int delta = -2; delta <= 2; ++delta) {
        const auto cur_pc = static_cast<ps2sdk::GuestAddress>(
            static_cast<ps2sdk::i64>(pc) + static_cast<ps2sdk::i64>(delta) * 4);
        const auto it = reach.insn_map.find(cur_pc);
        if (it == reach.insn_map.end()) continue;
        const auto d = ps2sdk::mips::R5900Decoder::Decode(cur_pc, it->second);
        oss << (delta == 0 ? "  > " : "    ")
            << "0x" << std::hex << std::setw(8) << std::setfill('0') << cur_pc
            << "  " << std::setw(8) << it->second << std::dec
            << "  " << ps2sdk::mips::R5900Decoder::Disassemble(d);
        if (delta == 0 && !d.is_supported && !d.note.empty()) {
            oss << "  ; " << d.note;
        }
        oss << "\n";
    }
}

std::string FormatUnsupported(
    std::span<const ps2sdk::u8> elf_bytes,
    const ps2sdk::elf::ElfAnalysisResult& analysis,
    const ps2sdk::recompiler::RecompileOutput& recomp) {
    std::ostringstream oss;
    const auto reach = ps2sdk::analysis::ReachabilityAnalyzer::Analyze(elf_bytes, analysis);

    std::size_t likely_code_total = 0;
    std::size_t likely_float_total = 0;
    std::size_t likely_ascii_total = 0;
    std::size_t likely_mask_total = 0;
    std::size_t reachable_traps = 0;
    std::size_t unreachable_traps = 0;

    std::map<std::pair<ps2sdk::u32, std::string>, std::size_t> frequency;
    std::map<std::pair<ps2sdk::u32, std::string>, std::size_t> code_frequency;
    std::map<std::pair<ps2sdk::u32, std::string>, std::size_t> reachable_frequency;
    std::map<std::pair<ps2sdk::u32, std::string>, ps2sdk::GuestAddress> first_pc;

    for (const auto& item : recomp.unsupported_report) {
        const auto key = std::make_pair(item.raw, item.reason);
        ++frequency[key];
        if (first_pc.find(key) == first_pc.end()) {
            first_pc[key] = item.pc;
        }
        const bool is_reach = reach.IsReachable(item.pc);
        if (is_reach) {
            ++reachable_traps;
            ++reachable_frequency[key];
        } else {
            ++unreachable_traps;
        }
        const auto tag = ClassifyUnsupportedWord(item.raw);
        switch (tag.kind) {
            case HeuristicKind::LikelyCode:
                ++likely_code_total;
                ++code_frequency[key];
                break;
            case HeuristicKind::LikelyFloat:
                ++likely_float_total;
                break;
            case HeuristicKind::LikelyAscii:
                ++likely_ascii_total;
                break;
            case HeuristicKind::LikelyMaskOrInt:
                ++likely_mask_total;
                break;
        }
    }
    const std::size_t likely_data_total = likely_float_total + likely_ascii_total + likely_mask_total;

    oss << "=== Unsupported R5900 Instruction Report (v0.19.36) ===\n"
        << "Translated:            " << recomp.translated_instructions << "\n"
        << "Unsupported:           " << recomp.unsupported_instructions << "\n"
        << "  Confirmed code:      " << recomp.confirmed_unsupported << "\n"
        << "  Probable code:       " << recomp.probable_unsupported << "\n"
        << "  Unknown region:      " << recomp.unknown_unsupported << "\n"
        << "Excluded data regions: " << recomp.excluded_data_regions
        << " (" << recomp.excluded_data_bytes << " bytes)\n"
        << "CFG Reachability (non-destructive):\n"
        << "  Seeds:               " << reach.TotalSeeds()
        << " (entry=" << reach.entry_seeds
        << ", prologues=" << reach.prologue_seeds
        << ", jal=" << reach.jal_seeds << ")\n"
        << "  Reachable insns:     " << reach.reachable_pcs.size() << "\n"
        << "  Reachable traps:     " << reachable_traps << "\n"
        << "  Unreachable traps:   " << unreachable_traps << "\n"
        << "  Delay slots marked:  " << reach.delay_slots_marked << "\n"
        << "  Unresolved JALR:     " << reach.unresolved_indirect_calls << "\n"
        << "  Unresolved JR/ERET:  " << reach.unresolved_indirect_jumps << "\n"
        << "  Unmapped targets:    " << reach.unmapped_control_targets << "\n"
        << "Heuristic breakdown (non-destructive):\n"
        << "  Likely real code:    " << likely_code_total << "\n"
        << "  Likely embedded data:" << " " << likely_data_total
        << " (float=" << likely_float_total
        << ", ascii=" << likely_ascii_total
        << ", mask/int=" << likely_mask_total << ")\n\n";

    if (recomp.unsupported_report.empty()) {
        oss << "All instructions in this ELF were decoded/translated with zero traps.\n";
        return oss.str();
    }

    auto sort_ranked = [](const auto& freq_map) {
        std::vector<std::pair<std::pair<ps2sdk::u32, std::string>, std::size_t>> ranked(
            freq_map.begin(), freq_map.end());
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
            if (a.second != b.second) return a.second > b.second;
            return a.first.first < b.first.first;
        });
        return ranked;
    };

    oss << "Unique unsupported encodings/reasons: " << frequency.size() << "\n";

    const auto& priority_map = !reachable_frequency.empty() ? reachable_frequency : code_frequency;
    const auto priority_ranked = sort_ranked(priority_map);
    if (!reachable_frequency.empty()) {
        oss << "Most frequent REACHABLE unsupported encodings (true CFG code paths):\n";
        const std::size_t r_limit = std::min<std::size_t>(priority_ranked.size(), 15);
        for (std::size_t i = 0; i < r_limit; ++i) {
            const auto& entry = priority_ranked[i];
            const auto tag = ClassifyUnsupportedWord(entry.first.first);
            const auto pc = first_pc[entry.first];
            oss << "  raw=0x" << std::hex << std::setw(8) << std::setfill('0') << entry.first.first
                << std::dec << " count=" << entry.second
                << " pc=0x" << std::hex << std::setw(8) << std::setfill('0') << pc << std::dec
                << " [" << tag.label << "] — " << entry.first.second << "\n";
        }
        oss << "\n";
    }

    if (!code_frequency.empty()) {
        const auto code_ranked = sort_ranked(code_frequency);
        oss << "Most frequent LIKELY REAL CODE unsupported encodings (all):\n";
        const std::size_t code_limit = std::min<std::size_t>(code_ranked.size(), 15);
        for (std::size_t i = 0; i < code_limit; ++i) {
            const auto& entry = code_ranked[i];
            const auto pc = first_pc[entry.first];
            const char* rflag = reach.IsReachable(pc) ? "REACH" : "UNREACH";
            oss << "  raw=0x" << std::hex << std::setw(8) << std::setfill('0') << entry.first.first
                << std::dec << " count=" << entry.second
                << " pc=0x" << std::hex << std::setw(8) << std::setfill('0') << pc << std::dec
                << " [" << rflag << "] — " << entry.first.second << "\n";
        }
        oss << "\n";
    }

    // Top Trap Context (+-2 neighboring instructions)
    if (!priority_ranked.empty()) {
        oss << "=== Top Trap Context (+-2 Neighboring Instructions) ===\n";
        const std::size_t ctx_limit = std::min<std::size_t>(priority_ranked.size(), 8);
        for (std::size_t i = 0; i < ctx_limit; ++i) {
            const auto& entry = priority_ranked[i];
            const auto pc = first_pc[entry.first];
            const auto tag = ClassifyUnsupportedWord(entry.first.first);
            const char* rflag = reach.IsReachable(pc) ? "REACHABLE" : "UNREACHABLE";
            oss << "Trap #" << (i + 1) << ": raw=0x" << std::hex << std::setw(8) << std::setfill('0')
                << entry.first.first << std::dec << " (count=" << entry.second
                << ") @ PC=0x" << std::hex << std::setw(8) << std::setfill('0') << pc << std::dec
                << " [" << rflag << " | " << tag.label << "]\n";
            AppendTrapContext(oss, reach, pc);
            oss << "\n";
        }
    }

    const auto ranked = sort_ranked(frequency);
    oss << "Most frequent unsupported encodings (all):\n";
    const std::size_t summary_limit = std::min<std::size_t>(ranked.size(), 20);
    for (std::size_t i = 0; i < summary_limit; ++i) {
        const auto& entry = ranked[i];
        const auto tag = ClassifyUnsupportedWord(entry.first.first);
        oss << "  raw=0x" << std::hex << std::setw(8) << std::setfill('0') << entry.first.first
            << std::dec << " count=" << entry.second << " [" << tag.label << "] — " << entry.first.second << "\n";
    }

    oss << "\nFirst unsupported addresses:\n";
    const std::size_t limit = std::min<std::size_t>(recomp.unsupported_report.size(), 250);
    for (std::size_t i = 0; i < limit; ++i) {
        const auto& u = recomp.unsupported_report[i];
        const auto tag = ClassifyUnsupportedWord(u.raw);
        const char* rflag = reach.IsReachable(u.pc) ? "REACH" : "UNREACH";
        oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << u.pc
            << " raw=0x" << std::setw(8) << u.raw << std::dec
            << " op=0x" << std::hex << std::setw(2) << static_cast<int>(u.primary_opcode) << std::dec
            << " [" << rflag << "|" << u.category << "|" << tag.label << "]  " << u.reason << "\n";
    }
    if (recomp.unsupported_report.size() > limit) {
        oss << "... +" << (recomp.unsupported_report.size() - limit) << " more.\n";
    }
    return oss.str();
}

std::vector<ps2sdk::u32> g_last_fb_argb;
int g_last_fb_w = 0;
int g_last_fb_h = 0;

ps2sdk::u64 PackGifTagLo(ps2sdk::u16 nloop, bool eop, bool pre, ps2sdk::u16 prim, ps2sdk::gif::GifMode flg, ps2sdk::u8 nreg) {
    return static_cast<ps2sdk::u64>(nloop & 0x7FFFu) |
           (eop ? (1ull << 15) : 0ull) |
           (pre ? (1ull << 46) : 0ull) |
           (static_cast<ps2sdk::u64>(prim & 0x7FFu) << 47) |
           (static_cast<ps2sdk::u64>(static_cast<ps2sdk::u8>(flg) & 0x3u) << 58) |
           (static_cast<ps2sdk::u64>(nreg & 0xFu) << 60);
}

ps2sdk::u64 PackXyz(ps2sdk::u16 px, ps2sdk::u16 py, ps2sdk::u32 pz) {
    return static_cast<ps2sdk::u64>(px << 4) |
           (static_cast<ps2sdk::u64>(py << 4) << 16) |
           (static_cast<ps2sdk::u64>(pz) << 32);
}

ps2sdk::u32 RgbaToArgb(ps2sdk::u32 rgba) {
    const ps2sdk::u32 r = (rgba & 0x000000FFu) << 16;
    const ps2sdk::u32 g = (rgba & 0x0000FF00u);
    const ps2sdk::u32 b = (rgba & 0x00FF0000u) >> 16;
    const ps2sdk::u32 a = (rgba & 0xFF000000u);
    return a | r | g | b;
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeGetSdkVersion(JNIEnv* env, jobject /* thiz */) {
    ps2sdk::Logger::Instance().Info("android-jni", "JNI bridge ready v0.19.36 (ARM64 + R5900 + PS2 runtime)");
    return env->NewStringUTF("0.19.36 (arm64-v8a)");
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

    // Live v0.9.1 PATH1 (VU1 XGKICK) + PATH2 (VIF1 DIRECT) + PATH3 (DMAC CH2 GIF) self-check
    ps2sdk::ee::EeRuntime demo_ee;
    ps2sdk::gs::GraphicsBridge bridge;
    bridge.Init(
        640, 448,
        [&](ps2sdk::GuestAddress a) { return demo_ee.Read32(a); },
        [&](ps2sdk::GuestAddress a) { return demo_ee.Read64(a); });
    bridge.Gs().ClearFramebuffer(0xFF181412u);  // Dark slate RGBA

    bridge.SetPresentCallback([](std::span<const ps2sdk::u32> rgba, ps2sdk::u32 w, ps2sdk::u32 h) {
        g_last_fb_w = static_cast<int>(w);
        g_last_fb_h = static_cast<int>(h);
        g_last_fb_argb.resize(rgba.size());
        for (std::size_t i = 0; i < rgba.size(); ++i) {
            g_last_fb_argb[i] = RgbaToArgb(rgba[i]);
        }
    });

    // PATH3: DMAC CH2 (GIF) source-chain END — Amber-Gold sprite (60,60)-(199,159)
    const ps2sdk::GuestAddress p3_tadr = 0x00010000u;
    demo_ee.Write64(p3_tadr + 0, 4ull | (7ull << 28));  // QWC=4, ID=END
    demo_ee.Write64(p3_tadr + 8, 0);
    demo_ee.Write64(p3_tadr + 16, PackGifTagLo(3, true, true, 6, ps2sdk::gif::GifMode::Packed, 1));
    demo_ee.Write64(p3_tadr + 24, 0x0Eull);
    demo_ee.Write64(p3_tadr + 32, 0xFF0B9EF5ull);  // R=245, G=158, B=11 (Amber)
    demo_ee.Write64(p3_tadr + 40, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Rgbaq));
    demo_ee.Write64(p3_tadr + 48, PackXyz(60, 60, 100));
    demo_ee.Write64(p3_tadr + 56, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    demo_ee.Write64(p3_tadr + 64, PackXyz(199, 159, 100));
    demo_ee.Write64(p3_tadr + 72, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    bridge.SubmitDmaGifChain(p3_tadr);

    // PATH2: DMAC CH1 (VIF1) DIRECT (128-bit aligned) — Teal sprite (240,140)-(399,249)
    const ps2sdk::GuestAddress p2_madr = 0x00020000u;
    demo_ee.Write32(p2_madr + 0, 0);
    demo_ee.Write32(p2_madr + 4, 0);
    demo_ee.Write32(p2_madr + 8, 0);
    demo_ee.Write32(p2_madr + 12, (0x50u << 24) | 4u);  // DIRECT imm=4 QW
    demo_ee.Write64(p2_madr + 16, PackGifTagLo(3, true, true, 6, ps2sdk::gif::GifMode::Packed, 1));
    demo_ee.Write64(p2_madr + 24, 0x0Eull);
    demo_ee.Write64(p2_madr + 32, 0xFFB0C94Eull);  // R=78, G=201, B=176 (Teal)
    demo_ee.Write64(p2_madr + 40, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Rgbaq));
    demo_ee.Write64(p2_madr + 48, PackXyz(240, 140, 200));
    demo_ee.Write64(p2_madr + 56, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    demo_ee.Write64(p2_madr + 64, PackXyz(399, 249, 200));
    demo_ee.Write64(p2_madr + 72, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    bridge.SubmitDmaVif1Normal(p2_madr, 5);

    // PATH1: VU1 XGKICK — Silver-White sprite (430,230)-(579,349)
    std::vector<ps2sdk::u8> vu_pkt(64, 0);
    auto put_u64 = [&](std::size_t off, ps2sdk::u64 v) { std::memcpy(vu_pkt.data() + off, &v, 8); };
    put_u64(0,  PackGifTagLo(3, true, true, 6, ps2sdk::gif::GifMode::Packed, 1));
    put_u64(8,  0x0Eull);
    put_u64(16, 0xFFDCDCDCull);  // R=220, G=220, B=220 (Silver)
    put_u64(24, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Rgbaq));
    put_u64(32, PackXyz(430, 230, 300));
    put_u64(40, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    put_u64(48, PackXyz(579, 349, 300));
    put_u64(56, static_cast<ps2sdk::u64>(ps2sdk::gs::GsReg::Xyz2));
    bridge.Vu1().UploadData(0, vu_pkt);
    bridge.Vu1().TriggerXgkick(0, 4);

    // VU1 MPG + MSCAL self-check (via DMAC CH1 VIF1): upload VADD.xyzw vf3, vf1, vf2 with E-bit
    bridge.Vu1().Core().SetVf(1, {1.f, 2.f, 3.f, 4.f});
    bridge.Vu1().Core().SetVf(2, {10.f, 20.f, 30.f, 40.f});
    const ps2sdk::GuestAddress mpg_madr = 0x00030000u;
    demo_ee.Write32(mpg_madr + 0, (0x4Au << 24) | (1u << 16) | 0u);  // MPG num=1 (2 words), addr=0
    demo_ee.Write32(mpg_madr + 4, 0x8000033Cu);                       // VU lower NOP
    demo_ee.Write32(mpg_madr + 8, (1u << 30) | (0xFu << 21) | (2u << 16) | (1u << 11) | (3u << 6) | 0x28u);
    demo_ee.Write32(mpg_madr + 12, (0x14u << 24) | 0u);               // MSCAL addr=0
    bridge.SubmitDmaVif1Normal(mpg_madr, 1);

    // GIF IMAGE 8x8 RGBA32 checkerboard texture upload (16 QWC = 256 bytes) -> textured sprite
    std::vector<ps2sdk::u64> tex_pkt;
    tex_pkt.reserve(2 + 16 * 2);
    tex_pkt.push_back(PackGifTagLo(16, true, false, 0, ps2sdk::gif::GifMode::Image, 0));
    tex_pkt.push_back(0ull);
    for (int ty = 0; ty < 8; ++ty) {
        for (int tx = 0; tx < 8; tx += 2) {
            const ps2sdk::u32 c0 = ((tx + ty) & 1) ? 0xFF0B9EF5u : 0xFF282828u;      // Amber / Graphite
            const ps2sdk::u32 c1 = ((tx + 1 + ty) & 1) ? 0xFF0B9EF5u : 0xFF282828u;
            tex_pkt.push_back(static_cast<ps2sdk::u64>(c0) | (static_cast<ps2sdk::u64>(c1) << 32));
        }
    }
    bridge.SubmitGifQwordsU64(tex_pkt);
    bridge.DrawTexturedSpriteFromVram(420, 48, 579, 191, 8, 8, 0, 400);

    // v0.9.1: Upload 8x8 4-bit CLUT4 sprite indices (32 B = 2 QWC) + 16-entry RGBA32 palette (64 B = 4 QWC)
    std::vector<ps2sdk::u64> clut_pkt;
    const ps2sdk::u64 clut_tag_lo = 6ull | (1ull << 15) | (2ull << 58);  // NLOOP=6 QWC, EOP=1, FLG=IMAGE
    clut_pkt.push_back(clut_tag_lo);
    clut_pkt.push_back(0ull);
    // 2 QWC of 8x8 4-bit diagonal stripe indices (values 0..3)
    for (int row = 0; row < 8; row += 2) {
        ps2sdk::u64 q = 0;
        for (int b = 0; b < 8; ++b) {
            const int r = row + (b / 4);
            const int x0 = (b % 4) * 2;
            const ps2sdk::u64 i0 = static_cast<ps2sdk::u64>((x0 + r) & 3);
            const ps2sdk::u64 i1 = static_cast<ps2sdk::u64>((x0 + 1 + r) & 3);
            q |= (i0 | (i1 << 4)) << (b * 8);
        }
        clut_pkt.push_back(q);
    }
    // 4 QWC (16 x RGBA32 palette entries)
    const ps2sdk::u32 pal[16] = {
        0xFF202020u, 0xFF9EC746u, 0xFF0B9EF5u, 0xFFE6E6E6u,
        0xFF202020u, 0xFF202020u, 0xFF202020u, 0xFF202020u,
        0xFF202020u, 0xFF202020u, 0xFF202020u, 0xFF202020u,
        0xFF202020u, 0xFF202020u, 0xFF202020u, 0xFF202020u,
    };
    for (int i = 0; i < 16; i += 2) {
        clut_pkt.push_back(static_cast<ps2sdk::u64>(pal[i]) | (static_cast<ps2sdk::u64>(pal[i + 1]) << 32));
    }
    bridge.SubmitGifQwordsU64(clut_pkt);
    bridge.DrawClut4SpriteFromVram(80, 240, 207, 367, 8, 8, 256, 288, 420);

    // Semi-transparent 50% alpha overlay blending over P2 Teal corner
    bridge.DrawAlphaSprite(220, 140, 340, 260, 0x800B9EF5u, 500);

    bridge.PresentFrame();

    std::ostringstream oss;
    oss << ps2sdk::vulkan::ProbeVulkanCapabilities() << "\n"
        << bridge.FormatTelemetryReport() << "\n"
        << "=== Profiler Telemetry (Synthetic Baseline) ===\n"
        << "Average FPS:      " << s.average_fps << "\n"
        << "1% Low FPS:       " << s.one_percent_low_fps << "\n"
        << "Avg Frame Time:   " << s.avg_frame_ms << " ms\n"
        << "EE Main RAM:      " << (s.ram_bytes / (1024 * 1024)) << " MB\n"
        << "Audio Underruns:  " << s.audio_underruns << "\n";
    return env->NewStringUTF(oss.str().c_str());
}

extern "C" JNIEXPORT jintArray JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeGetLastFramebufferArgb(JNIEnv* env, jobject /* thiz */) {
    if (g_last_fb_argb.empty()) return nullptr;
    jintArray out = env->NewIntArray(static_cast<jsize>(g_last_fb_argb.size()));
    if (!out) return nullptr;
    env->SetIntArrayRegion(
        out, 0, static_cast<jsize>(g_last_fb_argb.size()),
        reinterpret_cast<const jint*>(g_last_fb_argb.data()));
    return out;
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
                                              : FormatUnsupported(bytes, analysis.Value(), recomp.Value()).c_str());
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
        return env->NewStringUTF(FormatUnsupported(bytes, analysis.Value(), recomp.Value()).c_str());
    }
    return env->NewStringUTF(ps2sdk::vulkan::ProbeVulkanCapabilities().c_str());
}

namespace {
ps2sdk::homelab::HomebrewSession g_homelab;
}  // namespace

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
    // Keep the ISO9660 disc session open in Homebrew Lab so LOADFILE/CDVD can read real files.
    g_homelab.OpenDiscSession(iso_path);
    const std::string combined = out_path + "|" + cnf.Value().boot2_path;
    return env->NewStringUTF(combined.c_str());
}

// =========================================================================
// Homebrew Lab & Game Preview JNI Bridge (v0.19.36)
// =========================================================================
// g_homelab defined above nativeExtractBootElf for DiscSession auto-mount

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewLoadElf(JNIEnv* env, jobject /* thiz */, jstring jpath) {
    if (!jpath) return env->NewStringUTF("ERROR: Empty path");
    const char* raw = env->GetStringUTFChars(jpath, nullptr);
    const std::string path = raw ? raw : "";
    if (raw) env->ReleaseStringUTFChars(jpath, raw);
    const bool ok = g_homelab.LoadElfOrDiscFromFile(path);
    return env->NewStringUTF(ok ? g_homelab.FormatStatusReport().c_str()
                                : ("LOAD FAILED: " + g_homelab.LastError()).c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewOpenDisc(JNIEnv* env, jobject /* thiz */, jstring jpath) {
    if (!jpath) return JNI_FALSE;
    const char* raw = env->GetStringUTFChars(jpath, nullptr);
    const std::string path = raw ? raw : "";
    if (raw) env->ReleaseStringUTFChars(jpath, raw);
    return g_homelab.OpenDiscSession(path) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewLoadDemoElf(JNIEnv* env, jobject /* thiz */) {
    const bool ok = g_homelab.LoadDemoElf();
    return env->NewStringUTF(ok ? g_homelab.FormatStatusReport().c_str()
                                : ("DEMO LOAD FAILED: " + g_homelab.LastError()).c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewCanRun(JNIEnv* /* env */, jobject /* thiz */) {
    return g_homelab.CanRun() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewStart(JNIEnv* /* env */, jobject /* thiz */) {
    return g_homelab.Start() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewPause(JNIEnv* /* env */, jobject /* thiz */) {
    g_homelab.Pause();
}

extern "C" JNIEXPORT void JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewResume(JNIEnv* /* env */, jobject /* thiz */) {
    g_homelab.Resume();
}

extern "C" JNIEXPORT void JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewStop(JNIEnv* /* env */, jobject /* thiz */) {
    g_homelab.Stop();
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewRestart(JNIEnv* /* env */, jobject /* thiz */) {
    return g_homelab.Restart() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewStepFrame(JNIEnv* /* env */, jobject /* thiz */, jint max_steps) {
    return g_homelab.StepFrame(max_steps > 0 ? static_cast<std::size_t>(max_steps) : 100000u) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jintArray JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewGetFramebufferArgb(JNIEnv* env, jobject /* thiz */) {
    const auto argb = g_homelab.GetFramebufferArgb();
    jintArray out = env->NewIntArray(static_cast<jsize>(argb.size()));
    if (!out) return nullptr;
    env->SetIntArrayRegion(out, 0, static_cast<jsize>(argb.size()), reinterpret_cast<const jint*>(argb.data()));
    return out;
}

extern "C" JNIEXPORT void JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewSetPadMask(JNIEnv* /* env */, jobject /* thiz */, jint mask) {
    g_homelab.SetPadMask(static_cast<ps2sdk::u16>(mask & 0xFFFF));
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewConfigure(JNIEnv* env, jobject /* thiz */, jint w, jint h, jstring jaspect) {
    const char* raw = jaspect ? env->GetStringUTFChars(jaspect, nullptr) : nullptr;
    const std::string aspect = raw ? raw : "4:3";
    if (raw) env->ReleaseStringUTFChars(jaspect, raw);
    return g_homelab.ConfigureResolution(static_cast<ps2sdk::u32>(w), static_cast<ps2sdk::u32>(h), aspect) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewGetStatus(JNIEnv* env, jobject /* thiz */) {
    const std::string report = g_homelab.FormatStatusReport();
    return env->NewStringUTF(report.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewGetDebugLog(JNIEnv* env, jobject /* thiz */, jstring jfilter) {
    const char* raw = jfilter ? env->GetStringUTFChars(jfilter, nullptr) : nullptr;
    const std::string filter = raw ? raw : "";
    if (raw) env->ReleaseStringUTFChars(jfilter, raw);
    const std::string log = g_homelab.FormatDebugLog(filter);
    return env->NewStringUTF(log.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewClearLog(JNIEnv* /* env */, jobject /* thiz */) {
    g_homelab.ClearLogs();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewGetPerfReport(JNIEnv* env, jobject /* thiz */) {
    const std::string report = g_homelab.Perf().FormatReport(
        g_homelab.InstructionsExecuted(), g_homelab.Config().backend_name);
    return env->NewStringUTF(report.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps2recomp_sdk_MainActivity_nativeHomebrewRunTestSuite(JNIEnv* env, jobject /* thiz */) {
    const auto results = ps2sdk::homelab::HomebrewTestSuite::RunAll();
    const std::string report = ps2sdk::homelab::HomebrewTestSuite::FormatReport(results);
    g_homelab.Log("TEST", "Executed HomebrewTestSuite (11 subsystem checks)");
    return env->NewStringUTF(report.c_str());
}
