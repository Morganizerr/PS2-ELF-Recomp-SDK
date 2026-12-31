#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

using ps2sdk::u32;
using ps2sdk::i32;
using ps2sdk::ee::Reg128;

static Reg128 MakeVf(float x, float y, float z, float w) {
    float v[4]{x, y, z, w};
    Reg128 r{};
    std::memcpy(&r, v, sizeof(r));
    return r;
}

static void UnpackVf(Reg128 r, float out[4]) {
    std::memcpy(out, &r, sizeof(float) * 4);
}

int main() {
    ps2sdk::mips::R5900Decoder decoder;

    // Exact 22 reachable trap encodings from Harvest Moon - Save the Homeland (SLUS_202.51) v0.9.2 report
    const std::vector<std::pair<u32, u32>> traps = {
        {0x00116698u, 0x700a46e9u}, // pcpyh
        {0x001169a4u, 0x70081ee9u}, // pcpyh
        {0x001286fcu, 0x4be51188u}, // vmaddx
        {0x00128918u, 0x4b0000e0u}, // vaddq
        {0x00128928u, 0x4bc0111cu}, // vmulq
        {0x00128958u, 0x4bc0109cu}, // vmulq
        {0x001289b8u, 0x4bc312feu}, // vopmula
        {0x001289bcu, 0x4bc2192eu}, // vopmum
        {0x001289fcu, 0x4be62a8bu}, // vmaddw
        {0x00128a0cu, 0x4be72acbu}, // vmaddw
        {0x00128a1cu, 0x4be82b0bu}, // vmaddw
        {0x00128a2cu, 0x4be92b4bu}, // vmaddw
        {0x00128a90u, 0x4be629cbu}, // vmaddw
        {0x00128accu, 0x4be621cau}, // vmaddz
        {0x00128b34u, 0x4bc62afeu}, // vopmula
        {0x00128b38u, 0x4bc531eeu}, // vopmum
        {0x00128b74u, 0x4b00425cu}, // vmulq
        {0x00128b78u, 0x4b0a49fdu}, // vabs
        {0x00128bb8u, 0x4a20019cu}, // vmulq
        {0x00128cb4u, 0x4b003a5cu}, // vmulq
        {0x00128cbcu, 0x4bc92a88u}, // vmaddx
        {0x00128f84u, 0x4be5217cu}, // vftoi0
    };

    for (const auto& [pc, raw] : traps) {
        const auto d = decoder.Decode(pc, raw);
        if (!d.is_supported) {
            std::cerr << "FAIL: PC=0x" << std::hex << pc << " raw=0x" << raw << " note=" << d.note << "\n";
            return 1;
        }
    }
    std::cout << "[PASS] All 22/22 Harvest Moon reachable trap encodings now decode as supported!\n";

    // Functional execution verification
    ps2sdk::ee::EeRuntime ee;

    // 1. PCPYH
    ee.SetGpr128(10, Reg128{0x1122334455667788ull, 0xAABBCCDDEEFF1234ull});
    ee.ExecMmiPcpyh(8, 10);
    const Reg128 p = ee.GetGpr128(8);
    assert(p.lo == 0x7788778877887788ull);
    assert(p.hi == 0x1234123412341234ull);
    std::cout << "[PASS] PCPYH exact 128-bit replication\n";

    // 2. VOPMULA + VOPMUM cross product: (1,2,3) x (4,5,6) = (-3, 6, -3)
    ee.SetCop2Vf(2, MakeVf(1.0f, 2.0f, 3.0f, 1.0f));
    ee.SetCop2Vf(3, MakeVf(4.0f, 5.0f, 6.0f, 1.0f));
    ee.ExecVu0MacroOpMula(2, 3, 0xEu);
    ee.ExecVu0MacroOpMum(4, 3, 2, 0xEu);
    float cross[4]{};
    UnpackVf(ee.GetCop2Vf(4), cross);
    assert(std::fabs(cross[0] - (-3.0f)) < 1e-5f);
    assert(std::fabs(cross[1] - ( 6.0f)) < 1e-5f);
    assert(std::fabs(cross[2] - (-3.0f)) < 1e-5f);
    std::cout << "[PASS] VOPMULA + VOPMUM cross product (-3, 6, -3)\n";

    // 3. VSQRT + VADDq + VMULq + VMADDbc
    ee.SetCop2Vf(5, MakeVf(16.0f, 9.0f, 4.0f, 1.0f));
    ee.ExecVu0MacroQ(0, 5, 0, 0, 1); // Q = sqrt(16) = 4
    assert(std::fabs(ee.GetVu0Q() - 4.0f) < 1e-5f);
    ee.ExecVu0MacroQOp(6, 0, 0x8u, 0); // vf6.x = vf0.x + Q = 4.0
    float v6[4]{};
    UnpackVf(ee.GetCop2Vf(6), v6);
    assert(std::fabs(v6[0] - 4.0f) < 1e-5f);
    ee.ExecVu0MacroQOp(7, 5, 0xEu, 1); // vf7.xyz = vf5.xyz * 4 = (64, 36, 16)
    float v7[4]{};
    UnpackVf(ee.GetCop2Vf(7), v7);
    assert(std::fabs(v7[0] - 64.0f) < 1e-5f && std::fabs(v7[1] - 36.0f) < 1e-5f && std::fabs(v7[2] - 16.0f) < 1e-5f);

    // VMADDw: vf8 = ACC + vf5 * vf2.w (=1)
    ee.SetCop2Vf(9, MakeVf(1.0f, 2.0f, 3.0f, 2.0f));
    ee.ExecVu0MacroAccBc(9, 9, 0xFu, 0, 3); // ACC = (2, 4, 6, 4)
    ee.ExecVu0MacroMaddBc(8, 5, 9, 0xFu, 3); // vf8 = (2+32, 4+18, 6+8, 4+2)
    float v8[4]{};
    UnpackVf(ee.GetCop2Vf(8), v8);
    assert(std::fabs(v8[0] - 34.0f) < 1e-5f && std::fabs(v8[1] - 22.0f) < 1e-5f && std::fabs(v8[2] - 14.0f) < 1e-5f);
    std::cout << "[PASS] VADDq + VMULq + VMADDbc verified\n";

    // 4. VABS & VFTOI0
    ee.SetCop2Vf(10, MakeVf(-7.5f, 3.25f, -0.5f, 12.9f));
    ee.ExecVu0MacroUnary(11, 10, 0xFu, 0); // VABS
    float v11[4]{};
    UnpackVf(ee.GetCop2Vf(11), v11);
    assert(std::fabs(v11[0] - 7.5f) < 1e-5f && std::fabs(v11[2] - 0.5f) < 1e-5f);
    ee.ExecVu0MacroUnary(12, 10, 0xFu, 1); // VFTOI0
    i32 i12[4]{};
    const Reg128 r12 = ee.GetCop2Vf(12);
    std::memcpy(i12, &r12, sizeof(i12));
    assert(i12[0] == -7 && i12[1] == 3 && i12[2] == 0 && i12[3] == 12);
    std::cout << "[PASS] VABS + VFTOI0 verified\n";

    std::cout << "ALL v0.9.3 TESTS PASSED\n";
    return 0;
}
