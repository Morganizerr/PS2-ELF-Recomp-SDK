#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace ps2sdk;

static u64 PackGifTagLo(u16 nloop, bool eop, bool pre, u16 prim, gif::GifMode flg, u8 nreg) {
    return static_cast<u64>(nloop & 0x7FFFu) |
           (eop ? (1ull << 15) : 0ull) |
           (pre ? (1ull << 46) : 0ull) |
           (static_cast<u64>(prim & 0x7FFu) << 47) |
           (static_cast<u64>(static_cast<u8>(flg) & 0x3u) << 58) |
           (static_cast<u64>(nreg & 0xFu) << 60);
}

static u64 PackDmaTagLo(u16 qwc, dma::DmaTagId id, GuestAddress addr = 0) {
    return static_cast<u64>(qwc) |
           (static_cast<u64>(static_cast<u8>(id) & 0x7u) << 28) |
           ((static_cast<u64>(addr) & 0x7FFFFFF0ull) << 32);
}

static u64 PackXyz(u16 px, u16 py, u32 pz) {
    return static_cast<u64>(px << 4) | (static_cast<u64>(py << 4) << 16) | (static_cast<u64>(pz) << 32);
}

int main() {
    ee::EeRuntime ee;
    gs::GraphicsBridge bridge;
    bool presented = false;
    u32 presented_w = 0, presented_h = 0;

    bridge.Init(
        640, 448,
        [&](GuestAddress a) { return ee.Read32(a); },
        [&](GuestAddress a) { return ee.Read64(a); });
    bridge.SetPresentCallback([&](std::span<const u32> rgba, u32 w, u32 h) {
        presented = !rgba.empty();
        presented_w = w;
        presented_h = h;
    });

    // ── PATH3: DMAC CH2 (GIF) source-chain END tag drawing a 10x10 red sprite at (20,30)-(29,39)
    const GuestAddress p3_tadr = 0x00010000u;
    // Tag: QWC=4 (1 GIFtag + 3 A+D writes), ID=END
    ee.Write64(p3_tadr + 0, PackDmaTagLo(4, dma::DmaTagId::End));
    ee.Write64(p3_tadr + 8, 0);
    // GIFtag: nloop=3, eop=true, pre=true, prim=6 (SPRITE), PACKED, nreg=1 (A+D = 0xE)
    ee.Write64(p3_tadr + 16, PackGifTagLo(3, true, true, 6, gif::GifMode::Packed, 1));
    ee.Write64(p3_tadr + 24, 0x0Eull);
    // Write 1: RGBAQ = 0xFF0000FF (R=255, G=0, B=0, A=255)
    ee.Write64(p3_tadr + 32, 0xFF0000FFull);
    ee.Write64(p3_tadr + 40, static_cast<u64>(gs::GsReg::Rgbaq));
    // Write 2: XYZ2 (20, 30)
    ee.Write64(p3_tadr + 48, PackXyz(20, 30, 100));
    ee.Write64(p3_tadr + 56, static_cast<u64>(gs::GsReg::Xyz2));
    // Write 3: XYZ2 (29, 39)
    ee.Write64(p3_tadr + 64, PackXyz(29, 39, 100));
    ee.Write64(p3_tadr + 72, static_cast<u64>(gs::GsReg::Xyz2));

    assert(bridge.SubmitDmaGifChain(p3_tadr));
    assert(bridge.Gs().ReadPixel(25, 35) == 0xFF0000FFu);
    assert(bridge.Stats().path3_gif_packets == 1);

    // ── PATH2: DMAC CH1 (VIF1) DIRECT drawing a 4x4 green sprite at (50,50)-(53,53)
    const GuestAddress p2_madr = 0x00020000u;
    // Word 0: VIF1 DIRECT imm=4 quadwords (16 words = 64 bytes)
    const u32 vif_direct = (0x50u << 24) | 4u;
    ee.Write32(p2_madr + 0, 0);
    ee.Write32(p2_madr + 4, 0);
    ee.Write32(p2_madr + 8, 0);
    ee.Write32(p2_madr + 12, vif_direct);  // 128-bit aligned payload starts at +16
    // Align GIF payload at +16
    ee.Write64(p2_madr + 16, PackGifTagLo(3, true, true, 6, gif::GifMode::Packed, 1));
    ee.Write64(p2_madr + 24, 0x0Eull);
    ee.Write64(p2_madr + 32, 0xFF00FF00ull);  // Green
    ee.Write64(p2_madr + 40, static_cast<u64>(gs::GsReg::Rgbaq));
    ee.Write64(p2_madr + 48, PackXyz(50, 50, 200));
    ee.Write64(p2_madr + 56, static_cast<u64>(gs::GsReg::Xyz2));
    ee.Write64(p2_madr + 64, PackXyz(53, 53, 200));
    ee.Write64(p2_madr + 72, static_cast<u64>(gs::GsReg::Xyz2));

    assert(bridge.SubmitDmaVif1Normal(p2_madr, 5)); // 1 QW VIF header + 4 QW DIRECT payload
    assert(bridge.Gs().ReadPixel(51, 51) == 0xFF00FF00u);
    assert(bridge.Stats().path2_direct_packets == 1);

    // ── PATH1: VU1 XGKICK forwarding a 1-QW GIFtag packet
    std::vector<u8> vu_data(64, 0);
    const u64 p1_lo = PackGifTagLo(1, true, true, 0, gif::GifMode::Packed, 1);
    const u64 p1_hi = 0x0Eull;
    std::memcpy(vu_data.data() + 0, &p1_lo, 8);
    std::memcpy(vu_data.data() + 8, &p1_hi, 8);
    assert(bridge.Vu1().UploadData(0, vu_data));
    assert(bridge.Vu1().TriggerXgkick(0, 1));
    assert(bridge.Stats().path1_xgkick_packets == 1);

    // ── Present frame to Vulkan staging callback
    bridge.PresentFrame();
    assert(presented && presented_w == 640 && presented_h == 448);
    assert(bridge.Stats().frames_presented == 1);
    assert(bridge.Gs().draw_calls == 2);
    assert(bridge.Gs().pixels_written == 100 + 16);

    std::cout << bridge.FormatTelemetryReport();
    std::cout << "test_v080_graphics_bridge: PASS\n";
    return 0;
}
