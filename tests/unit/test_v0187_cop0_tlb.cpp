#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <gtest/gtest.h>

namespace {
using namespace ps2sdk;

TEST(V0187Cop0Tlb, DecodesTlbInstructions) {
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1000, 0x42000001u).opcode, mips::Opcode::Tlbr);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1004, 0x42000002u).opcode, mips::Opcode::Tlbwi);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x1008, 0x42000006u).opcode, mips::Opcode::Tlbwr);
    EXPECT_EQ(mips::R5900Decoder::Decode(0x100C, 0x42000008u).opcode, mips::Opcode::Tlbp);
}

TEST(V0187Cop0Tlb, WritesReadsAndProbesIndexedEntry) {
    ee::EeRuntime runtime;
    runtime.SetCop0(0, 3);
    runtime.SetCop0(5, 0);
    runtime.SetCop0(10, 0x00401234u);
    runtime.SetCop0(2, 0x00012347u);
    runtime.SetCop0(3, 0x00023447u);
    ASSERT_TRUE(runtime.StepInterpreter(0x2000, 0x42000002u)); // TLBWI

    runtime.SetCop0(0, 3);
    ASSERT_TRUE(runtime.StepInterpreter(0x2004, 0x42000001u)); // TLBR
    EXPECT_EQ(runtime.GetCop0(10), 0x00401234u);
    EXPECT_EQ(runtime.GetCop0(2), 0x00012347u);
    EXPECT_EQ(runtime.GetCop0(3), 0x00023447u);

    runtime.SetCop0(10, 0x00401234u);
    ASSERT_TRUE(runtime.StepInterpreter(0x2008, 0x42000008u)); // TLBP
    EXPECT_EQ(runtime.GetCop0(0), 3u);
    runtime.SetCop0(10, 0x00801234u);
    ASSERT_TRUE(runtime.StepInterpreter(0x200C, 0x42000008u));
    EXPECT_EQ(runtime.GetCop0(0), 0x80000000u);
}

TEST(V0187Cop0Tlb, SnapshotPersistsTlbAndReadsLegacySnapshots) {
    ee::EeRuntime runtime;
    runtime.SetCop0(0, 7);
    runtime.SetCop0(10, 0x00805678u);
    runtime.SetCop0(2, 0x00034567u);
    runtime.SetCop0(3, 0x00045667u);
    runtime.ExecTlbwi();

    const auto snapshot = runtime.SaveState(false);
    ASSERT_EQ(snapshot.version, 4u);
    ee::EeRuntime restored;
    ASSERT_TRUE(restored.LoadState(snapshot));
    restored.SetCop0(0, 7);
    restored.ExecTlbr();
    EXPECT_EQ(restored.GetCop0(10), 0x00805678u);

    auto legacy = snapshot;
    legacy.version = 3;
    EXPECT_TRUE(restored.LoadState(legacy));
    restored.SetCop0(0, 7);
    restored.ExecTlbr();
    EXPECT_EQ(restored.GetCop0(10), 0u); // legacy snapshots initialize TLB state empty
}

TEST(V0187Cop0Tlb, NativeRecompilerEmitsTlbHelpers) {
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x3000, 0x42000001u)).find("ExecTlbr"), std::string::npos);
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x3004, 0x42000002u)).find("ExecTlbwi"), std::string::npos);
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x3008, 0x42000006u)).find("ExecTlbwr"), std::string::npos);
    EXPECT_NE(recompiler::StaticRecompiler::TranslateInstruction(
                  mips::R5900Decoder::Decode(0x300C, 0x42000008u)).find("ExecTlbp"), std::string::npos);
}

} // namespace
