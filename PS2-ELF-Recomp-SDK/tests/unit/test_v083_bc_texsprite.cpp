#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

using namespace ps2sdk;

static ee::Reg128 PackVf(float x, float y, float z, float w) {
    ee::Reg128 r{};
    const float v[4] = {x, y, z, w};
    std::memcpy(&r, v, sizeof(v));
    return r;
}

int main() {
    // 1. Verify Harvest Moon trap: raw=0x4b0318c1 (COP2 VADDy.x vf3, vf3, vf3y)
    const u32 hm_vaddy = 0x4b0318c1u;
    const auto d = mips::R5900Decoder::Decode(0x00128908u, hm_vaddy);
    assert(d.is_supported);
    assert(d.opcode == mips::Opcode::VaddBc);
    assert(d.rs == 0x18u);          // dest = 1000b (.x only)
    assert((d.raw & 0x3u) == 1u); // bc = y (lane 1)
    assert(mips::R5900Decoder::Disassemble(d) == "vadd_bc");
    const auto cpp = recompiler::StaticRecompiler::TranslateInstruction(d);
    assert(cpp.find("ExecVu0MacroBc") != std::string::npos);

    ee::EeRuntime ee;
    ee.SetCop2Vf(3, PackVf(5.f, 10.f, 20.f, 30.f));
    assert(ee.StepInterpreter(0x00128908u, hm_vaddy));
    const auto out_reg = ee.GetCop2Vf(3);
    float out[4]{};
    std::memcpy(out, &out_reg, sizeof(out));
    assert(out[0] == 15.f);  // x = 5 + 10 (y lane broadcast)
    assert(out[1] == 10.f);  // y unchanged
    assert(out[2] == 20.f);  // z unchanged
    assert(out[3] == 30.f);  // w unchanged

    // 2. Verify GIF IMAGE 8x8 RGBA32 checkerboard upload (16 QWC = 256 B) & textured sprite sampling
    gs::GraphicsBridge bridge;
    bridge.Init(
        640, 448,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });

    std::vector<u64> tex_pkt;
    tex_pkt.push_back(16ull | (1ull << 15) | (2ull << 58));  // nloop=16, eop=1, IMAGE
    tex_pkt.push_back(0ull);
    for (int ty = 0; ty < 8; ++ty) {
        for (int tx = 0; tx < 8; tx += 2) {
            const u32 c0 = ((tx + ty) & 1) ? 0xFF0B9EF5u : 0xFF282828u;
            const u32 c1 = ((tx + 1 + ty) & 1) ? 0xFF0B9EF5u : 0xFF282828u;
            tex_pkt.push_back(static_cast<u64>(c0) | (static_cast<u64>(c1) << 32));
        }
    }
    const auto st = bridge.SubmitGifQwordsU64(tex_pkt);
    assert(st.image_qwords == 16);
    assert(bridge.Stats().vram_bytes_uploaded == 256);

    bridge.DrawTexturedSpriteFromVram(0, 0, 15, 15, 8, 8, 0, 100);
    assert(bridge.Gs().ReadPixel(0, 0) == 0xFF282828u);  // (0,0) graphite
    assert(bridge.Gs().ReadPixel(2, 0) == 0xFF0B9EF5u);  // (1,0) amber
    assert(bridge.Stats().textured_sprites == 1);
    assert(bridge.Gs().draw_calls == 1);

    std::cout << bridge.FormatTelemetryReport();
    std::cout << "test_v083_bc_texsprite: PASS\n";
    return 0;
}
