#include "ps2sdk/homelab/iop_rpc_hle.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

int main() {
    ps2sdk::homelab::IopRpcHle rpc;
    bool called = false;
    rpc.SetModuleLoadCallback([&](std::string_view name,
                                  std::span<const ps2sdk::u8> image,
                                  ps2sdk::u32* module_id,
                                  std::string* error) {
        called = true;
        if (name != "cdrom0:/MODULES/TEST.IRX" || image.size() != 4u ||
            image[0] != 0x7Fu || image[1] != 'E') {
            if (error) *error = "callback received unexpected module payload";
            return false;
        }
        if (module_id) *module_id = 37u;
        if (error) error->clear();
        return true;
    });

    const std::vector<ps2sdk::u8> image{0x7Fu, 'E', 'L', 'F'};
    ps2sdk::u32 module_id = 0u;
    std::string error;
    if (!rpc.LoadModuleBytes("cdrom0:/MODULES/TEST.IRX", image,
                             &module_id, nullptr, &error)) {
        std::cerr << "FAIL: " << error << '\n';
        return 1;
    }
    if (!called || module_id != 37u || rpc.LoadedModuleCount() != 1u) {
        std::cerr << "FAIL: upstream callback result was not propagated\n";
        return 2;
    }

    rpc.SetModuleLoadCallback([](std::string_view, std::span<const ps2sdk::u8>,
                                 ps2sdk::u32*, std::string* error_out) {
        if (error_out) *error_out = "deliberate upstream rejection";
        return false;
    });
    if (rpc.LoadModuleBytes("bad.irx", image, nullptr, nullptr, &error) ||
        error != "deliberate upstream rejection") {
        std::cerr << "FAIL: upstream rejection was not propagated honestly\n";
        return 3;
    }
    std::cout << "PASS: LOADFILE module callback dispatch, module ID propagation, and rejection handling\n";
    return 0;
}
