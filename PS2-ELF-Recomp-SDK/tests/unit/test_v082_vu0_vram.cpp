#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"
#include "ps2sdk/recompiler/recompiler.hpp"

#include <cassert>
#include <cstring>
#include <iostream>

using namespace ps2sdk;

static ee::Reg128 PackVf(float x, float y, float z, float w) {
    ee::Reg128 r{};
    const float v[4] = {x, y, z, w};
    std::memcpy(&r, v, sizeof(v));
    return r;
}

int main() {
    // 1. Verify Harvest Moon #1 reachable trap: raw=0x4bc31128 (VADD.xyz vf04, vf02, vf03)
    const u32 hm_vadd = 0x4bc31128u;
    const auto d = mips::R5900Decoder::Decode(0x00128888u, hm_vadd);
    assert(d.is_supported);
    assert(d.opcode == mips::Opcode::Vadd);
    assert(d.rs == 0x1Eu); // dest = 1110b (x, y, z)
    assert(mips::R5900Decoder::Disassemble(d) == "vadd");
    const auto cpp = recompiler::StaticRecompiler::TranslateInstruction(d);
    assert(cpp.find("ExecVu0MacroVec") != std::string::npos);

    ee::EeRuntime ee;
    ee.SetCop2Vf(d.fs, PackVf(1.f, 2.f, 3.f, 4.f));
    ee.SetCop2Vf(d.ft, PackVf(10.f, 20.f, 30.f, 40.f));
    ee.SetCop2Vf(d.fd, PackVf(99.f, 99.f, 99.f, 77.f));
    assert(ee.StepInterpreter(0x00128888u, hm_vadd));
    const auto out_reg = ee.GetCop2Vf(d.fd);
    float out[4]{};
    std::memcpy(out, &out_reg, sizeof(out));
    assert(out[0] == 11.f);
    assert(out[1] == 22.f);
    assert(out[2] == 33.f);
    assert(out[3] == 77.f);  // w lane NOT masked (dest = 1110b)

    // 2. Verify VU1 MPG + MSCAL + GIF IMAGE VRAM staging via GraphicsBridge
    gs::GraphicsBridge bridge;
    bridge.Init(
        640, 448,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });

    bridge.Vu1().Core().SetVf(1, {1.f, 2.f, 3.f, 4.f});
    bridge.Vu1().Core().SetVf(2, {10.f, 20.f, 30.f, 40.f});
    const GuestAddress mpg_madr = 0x00030000u;
    ee.Write32(mpg_madr + 0, (0x4Au << 24) | (1u << 16) | 0u);  // MPG num=1 (2 words)
    ee.Write32(mpg_madr + 4, 0x8000033Cu);                       // VU lower NOP
    ee.Write32(mpg_madr + 8, (1u << 30) | (0xFu << 21) | (2u << 16) | (1u << 11) | (3u << 6) | 0x28u);
    ee.Write32(mpg_madr + 12, (0x14u << 24) | 0u);               // MSCAL 0
    assert(bridge.SubmitDmaVif1Normal(mpg_madr, 1));
    assert(bridge.Stats().vu1_mpg_uploads == 1);
    assert(bridge.Stats().vu1_mscal_runs == 1);
    const auto vf3 = bridge.Vu1().Core().GetVf(3);
    assert(vf3.x == 11.f && vf3.y == 22.f && vf3.z == 33.f && vf3.w == 44.f);

    const u64 img_tag = 4ull | (1ull << 15) | (2ull << 58);  // nloop=4, eop=1, flg=IMAGE(2)
    const u64 img_pkt[10] = {
        img_tag, 0ull,
        0x1111111111111111ull, 0x2222222222222222ull,
        0x3333333333333333ull, 0x4444444444444444ull,
        0x5555555555555555ull, 0x6666666666666666ull,
        0x7777777777777777ull, 0x8888888888888888ull,
    };
    const auto st = bridge.SubmitGifQwordsU64(img_pkt);
    assert(st.image_qwords == 4);
    assert(bridge.Stats().vram_bytes_uploaded == 64);
    assert(bridge.VramStaging().size() == 64);

    std::cout << bridge.FormatTelemetryReport();
    std::cout << "test_v082_vu0_vram: PASS\n";
    return 0;
}
