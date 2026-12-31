#include "ps2sdk/homelab/homelab_session.hpp"
#include "ps2sdk/mips/r5900_decoder.hpp"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

int main() {
    using namespace ps2sdk;
    using namespace ps2sdk::homelab;

    // 1. Verify the 3 live v0.9.0 SLUS_202.51 traps decode as VSQRT
    for (u32 raw : {0x4a0303bdu, 0x4a0503bdu, 0x4a0703bdu}) {
        const auto d = mips::R5900Decoder::Decode(0x00128910u, raw);
        assert(d.is_supported && d.opcode == mips::Opcode::Vsqrt);
        assert(mips::R5900Decoder::Disassemble(d) == "vsqrt");
    }

    // Verify VSQRT execution: Q = sqrt(|16.0f|) = 4.0f
    ee::EeRuntime ee;
    ee::Reg128 vf3{};
    const float vals[4] = {16.f, 0.f, 0.f, 0.f};
    std::memcpy(&vf3, vals, sizeof(vals));
    ee.SetCop2Vf(3, vf3);
    assert(ee.StepInterpreter(0x00128910u, 0x4a0303bdu));
    assert(std::fabs(ee.GetVu0Q() - 4.0f) < 1e-4f);
    std::cout << "VSQRT OK: Q=" << ee.GetVu0Q() << "\n";

    // 2. Verify real end-to-end ELF32 -> R5900 -> DMAC CH2 MMIO -> GIF -> GS pixels!
    HomebrewSession s;
    assert(s.LoadDemoElf());
    assert(s.CanRun());
    assert(s.Start());
    s.StepFrame(500);

    const u32 bg = s.Bridge().Gs().ReadPixel(10, 10);
    const u32 amber = s.Bridge().Gs().ReadPixel(150, 150);
    const u32 teal = s.Bridge().Gs().ReadPixel(450, 250);
    std::cout << std::flush << "Demo ELF Status: draw_calls=" << s.Bridge().Gs().draw_calls
              << " pixels=" << s.Bridge().Gs().pixels_written
              << " insns=" << s.InstructionsExecuted()
              << " bg=0x" << std::hex << bg
              << " amber=0x" << amber
              << " teal=0x" << teal << std::dec << "\n";
    assert(s.Bridge().Gs().draw_calls == 2);
    assert(amber == 0xFF0B9EF5u);
    assert(teal == 0xFFB0C94Eu);
    std::cout << "test_v091_mmio_demo: PASS\n";
    return 0;
}
