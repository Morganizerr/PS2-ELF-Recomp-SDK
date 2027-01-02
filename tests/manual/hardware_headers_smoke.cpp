#include "ps2sdk/dma/dma_controller.hpp"
#include "ps2sdk/sif/sif.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/iop/irx_loader.hpp"
#include "ps2sdk/vif/vif_packet.hpp"
#include "ps2sdk/gif/gif_packet.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/gs/gs_swizzled_vram.hpp"
#include "ps2sdk/gs/graphics_bridge.hpp"
#include "ps2sdk/spu2/spu2.hpp"
#include "ps2sdk/vu1/vu1_runtime.hpp"
#include <array>

int main() {
    ps2sdk::dma::DmaController dma;
    ps2sdk::sif::SifInterface sif;
    ps2sdk::iop::IopRuntime iop;
    ps2sdk::iop::IrxLoader irx;
    ps2sdk::spu2::Spu2State spu;
    std::array<ps2sdk::i16, 32> pcm{};
    (void)spu.MixSamples(pcm);
    return (dma.ReadDstat() == 0 && sif.ServerCount() == 0 &&
            iop.RamSize() > 0 && irx.Modules().empty()) ? 0 : 1;
}
