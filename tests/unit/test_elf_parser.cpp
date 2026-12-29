#include <gtest/gtest.h>

#include "ps2sdk/elf/elf_analyzer.hpp"
#include "ps2sdk/elf/iso_extractor.hpp"
#include "ps2sdk/logger.hpp"
#include "ps2sdk/result.hpp"
#include "synthetic_elf_builder.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace ps2sdk;
using namespace ps2sdk::elf;

TEST(ElfAnalyzerTest, ParsesValidSyntheticPs2Elf) {
    const auto data = test::BuildValidSyntheticPs2Elf();
    const auto res = ElfAnalyzer::AnalyzeBuffer(data, "synthetic.elf");
    ASSERT_TRUE(res.Ok());

    const auto& info = res.Value();
    EXPECT_TRUE(info.valid_ps2_elf);
    EXPECT_EQ(info.ErrorCount(), 0u);
    EXPECT_EQ(info.header.ei_class, ELFCLASS32);
    EXPECT_EQ(info.header.ei_data, ELFDATA2LSB);
    EXPECT_EQ(info.header.machine, EM_MIPS);
    EXPECT_EQ(info.header.type, ET_EXEC);
    EXPECT_EQ(info.header.entry, 0x00100000u);
    EXPECT_EQ(info.segments.size(), 1u);
    EXPECT_EQ(info.sections.size(), 6u);
    EXPECT_EQ(info.executable_regions.size(), 1u);
    EXPECT_EQ(info.executable_regions[0].instruction_count, 6u);
}

TEST(ElfAnalyzerTest, ResolvesSymbolsAndRelocations) {
    const auto data = test::BuildValidSyntheticPs2Elf();
    const auto res = ElfAnalyzer::AnalyzeBuffer(data, "synthetic.elf");
    ASSERT_TRUE(res.Ok());
    const auto& info = res.Value();

    ASSERT_EQ(info.symbols.size(), 2u);
    EXPECT_EQ(info.symbols[1].name, "helper_fn");
    EXPECT_EQ(info.symbols[1].value, 0x00100010u);
    EXPECT_TRUE(info.symbols[1].IsFunction());

    ASSERT_EQ(info.relocations.size(), 1u);
    EXPECT_EQ(info.relocations[0].offset, 0x00100000u);
    EXPECT_EQ(info.relocations[0].type, R_MIPS_26);
    EXPECT_EQ(info.relocations[0].symbol_index, 1u);
}

TEST(ElfAnalyzerTest, DetectsFunctionCandidatesAndBranchTargets) {
    const auto data = test::BuildValidSyntheticPs2Elf();
    const auto res = ElfAnalyzer::AnalyzeBuffer(data, "synthetic.elf");
    ASSERT_TRUE(res.Ok());
    const auto& info = res.Value();

    // Expect entry (_start at 0x00100000) and helper_fn (at 0x00100010)
    EXPECT_EQ(info.function_candidates.size(), 2u);
    // Expect JAL (0x00100000 -> 0x00100010) and BEQ (0x00100008 -> 0x00100010)
    EXPECT_EQ(info.branch_targets.size(), 2u);

    const auto jal_it = std::find_if(
        info.branch_targets.begin(), info.branch_targets.end(),
        [](const BranchTarget& b) { return b.kind == "JAL"; });
    ASSERT_NE(jal_it, info.branch_targets.end());
    EXPECT_EQ(jal_it->source_vaddr, 0x00100000u);
    EXPECT_EQ(jal_it->target_vaddr, 0x00100010u);
}

TEST(ElfAnalyzerTest, ExtractsMipsInstructionsCorrectly) {
    const auto data = test::BuildValidSyntheticPs2Elf();
    const auto res = ElfAnalyzer::AnalyzeBuffer(data, "synthetic.elf");
    ASSERT_TRUE(res.Ok());
    const auto insns_res = ElfAnalyzer::ExtractInstructions(data, res.Value().executable_regions[0]);
    ASSERT_TRUE(insns_res.Ok());
    ASSERT_EQ(insns_res.Value().size(), 6u);
    EXPECT_EQ(insns_res.Value()[0].vaddr, 0x00100000u);
    EXPECT_EQ(insns_res.Value()[0].raw, 0x0C040004u);
    EXPECT_EQ(insns_res.Value()[4].raw, 0x03E00008u);
}

TEST(ElfAnalyzerTest, RejectsTruncatedAndMalformedElfs) {
    // Truncated
    std::vector<u8> tiny(10, 0);
    auto r1 = ElfAnalyzer::AnalyzeBuffer(tiny, "tiny.elf");
    ASSERT_TRUE(r1.Ok());
    EXPECT_FALSE(r1.Value().valid_ps2_elf);
    EXPECT_GT(r1.Value().ErrorCount(), 0u);

    // Bad magic
    auto bad_magic = test::BuildValidSyntheticPs2Elf();
    bad_magic[0] = 0x00;
    auto r2 = ElfAnalyzer::AnalyzeBuffer(bad_magic, "bad_magic.elf");
    ASSERT_TRUE(r2.Ok());
    EXPECT_FALSE(r2.Value().valid_ps2_elf);

    // Wrong machine (x86 = 3 instead of EM_MIPS = 8)
    auto bad_arch = test::BuildValidSyntheticPs2Elf();
    test::WriteLe16At(bad_arch, 18, 3);
    auto r3 = ElfAnalyzer::AnalyzeBuffer(bad_arch, "bad_arch.elf");
    ASSERT_TRUE(r3.Ok());
    EXPECT_FALSE(r3.Value().valid_ps2_elf);

    // Unaligned entry point
    auto bad_entry = test::BuildValidSyntheticPs2Elf();
    test::WriteLe32At(bad_entry, 24, 0x00100002u);
    auto r4 = ElfAnalyzer::AnalyzeBuffer(bad_entry, "bad_entry.elf");
    ASSERT_TRUE(r4.Ok());
    EXPECT_FALSE(r4.Value().valid_ps2_elf);
}

TEST(BinaryClassifierTest, DistinguishesElfIsoAndRawData) {
    const auto elf_data = test::BuildValidSyntheticPs2Elf();
    EXPECT_EQ(ClassifyBinaryFile(elf_data), BinaryFileKind::Elf32);

    std::vector<u8> iso_mock(0x8010, 0);
    iso_mock[0x8001] = 'C';
    iso_mock[0x8002] = 'D';
    iso_mock[0x8003] = '0';
    iso_mock[0x8004] = '0';
    iso_mock[0x8005] = '1';
    EXPECT_EQ(ClassifyBinaryFile(iso_mock), BinaryFileKind::Iso9660);

    std::vector<u8> raw = {0xDE, 0xAD, 0xBE, 0xEF};
    EXPECT_EQ(ClassifyBinaryFile(raw), BinaryFileKind::RawData);
}

TEST(LoggerAndResultTest, StructuredJsonAndErrorPropagation) {
    std::string captured;
    auto& log = Logger::Instance();
    log.SetLevel(LogLevel::Debug);
    log.SetFormat(LogFormat::Json);
    log.SetSink([&](const LogRecord&, const std::string& formatted) {
        captured = formatted;
    });
    log.Info("unit", "hello \"world\"");
    log.ResetDefaultSink();
    log.SetFormat(LogFormat::Text);

    EXPECT_NE(captured.find("\"level\":\"INFO\""), std::string::npos);
    EXPECT_NE(captured.find("\\\"world\\\""), std::string::npos);

    const auto err = Result<int>::Err(ErrorCode::InvalidFormat, "bad header", "test");
    EXPECT_FALSE(err.Ok());
    EXPECT_EQ(err.GetError().code, ErrorCode::InvalidFormat);
}
