#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using namespace ps2sdk;

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static ee::Reg128 PackVf(float x, float y, float z, float w) {
    ee::Reg128 r{};
    const float f[4] = {x, y, z, w};
    std::memcpy(&r, f, sizeof(f));
    return r;
}

int main() {
    // 1. Verify exact decoding of the 3 live SLUS_202.51 v0.8.3 traps
    const auto d0 = mips::R5900Decoder::Decode(0x001289f0u, 0x4be611bcu);
    const auto d1 = mips::R5900Decoder::Decode(0x001289f4u, 0x4be618bdu);
    const auto d2 = mips::R5900Decoder::Decode(0x001289f8u, 0x4be620beu);
    assert(d0.is_supported && d0.opcode == mips::Opcode::VmulaBc && (d0.raw & 3u) == 0u);
    assert(d1.is_supported && d1.opcode == mips::Opcode::VmaddaBc && (d1.raw & 3u) == 1u);
    assert(d2.is_supported && d2.opcode == mips::Opcode::VmaddaBc && (d2.raw & 3u) == 2u);
    assert(mips::R5900Decoder::Disassemble(d0) == "vmula_bc");
    assert(mips::R5900Decoder::Disassemble(d1) == "vmadda_bc");
    assert(mips::R5900Decoder::Disassemble(d2) == "vmadda_bc");
    assert(recompiler::StaticRecompiler::TranslateInstruction(d0).find("ExecVu0MacroAccBc") != std::string::npos);

    // 2. Verify VU0 ACC execution: VMULAbc + VMADDAbc + VMADDAbc
    ee::EeRuntime ee;
    ee.SetCop2Vf(2, PackVf(1.0f, 2.0f, 3.0f, 4.0f));
    ee.SetCop2Vf(3, PackVf(10.0f, 20.0f, 30.0f, 40.0f));
    ee.SetCop2Vf(4, PackVf(100.0f, 200.0f, 300.0f, 400.0f));
    ee.SetCop2Vf(6, PackVf(2.0f, 3.0f, 4.0f, 5.0f));

    assert(ee.StepInterpreter(0x001289f0u, 0x4be611bcu));  // ACC = vf2 * vf6.x (2)
    assert(ee.StepInterpreter(0x001289f4u, 0x4be618bdu));  // ACC += vf3 * vf6.y (3)
    assert(ee.StepInterpreter(0x001289f8u, 0x4be620beu));  // ACC += vf4 * vf6.z (4)

    assert(Near(ee.GetVu0Acc(0), 2.0f + 30.0f + 400.0f));
    assert(Near(ee.GetVu0Acc(1), 4.0f + 60.0f + 800.0f));
    assert(Near(ee.GetVu0Acc(2), 6.0f + 90.0f + 1200.0f));
    assert(Near(ee.GetVu0Acc(3), 8.0f + 120.0f + 1600.0f));
    std::cout << "VU0 ACC OK: [" << ee.GetVu0Acc(0) << ", " << ee.GetVu0Acc(1)
              << ", " << ee.GetVu0Acc(2) << ", " << ee.GetVu0Acc(3) << "]\n";

    // 3. Verify CLUT4 + Alpha blending in GraphicsBridge
    gs::GraphicsBridge bridge;
    bridge.Init(
        64, 64,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });

    std::vector<u64> pkt;
    pkt.push_back(6ull | (1ull << 15) | (2ull << 58));  // 6 QWC IMAGE
    pkt.push_back(0ull);
    for (int i = 0; i < 4; ++i) pkt.push_back(0x1010101010101010ull);  // alt 0, 1
    pkt.push_back(0xFF000000ull | (0xFF0000FFull << 32));              // pal[0]=black, pal[1]=red
    for (int i = 0; i < 6; ++i) pkt.push_back(0xFF000000ull);
    bridge.SubmitGifQwordsU64(pkt);

    bridge.DrawClut4SpriteFromVram(0, 0, 7, 7, 8, 8, 0, 32, 100);
    assert(bridge.Stats().clut_sprites == 1);
    const u32 p0 = bridge.Gs().ReadPixel(0, 0);
    const u32 p1 = bridge.Gs().ReadPixel(1, 0);
    assert((p0 & 0xFFu) == 0x00u);
    assert((p1 & 0xFFu) == 0xFFu);

    bridge.DrawAlphaSprite(0, 0, 7, 7, 0x80FF0000u, 200);
    assert(bridge.Stats().alpha_blended_sprites == 1);
    const u32 blended = bridge.Gs().ReadPixel(1, 0);
    const u32 r = blended & 0xFFu;
    const u32 b = (blended >> 16) & 0xFFu;
    assert(r > 100 && r < 150 && b > 100 && b < 150);
    std::cout << "CLUT4 + Alpha OK: r=" << r << " b=" << b << "\n";

    std::cout << bridge.FormatTelemetryReport();
    std::cout << "test_v084_acc_clut_alpha: PASS\n";
    return 0;
}
