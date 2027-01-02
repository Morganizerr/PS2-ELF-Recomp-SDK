#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/homelab/ee_syscalls.hpp"
#include "ps2sdk/iop/ee_iop_host_adapter.hpp"
#include "ps2x/iop/iop_subsystem.h"

#include <array>
#include <cstdint>
#include <iostream>

int main() {
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::iop::EeIopHostAdapter host(ee);
    ps2x::iop::IopSubsystem iop(host);
    host.AttachSubsystem(iop);

    ps2sdk::homelab::EeSyscallDispatcher syscalls;
    syscalls.SetSifDmaCallback([&](ps2sdk::u32 src, ps2sdk::u32 dst, ps2sdk::u32 size) {
        if (size == 0u || size > 32u * 1024u * 1024u) return false;
        std::array<ps2sdk::u8, 16> payload{};
        return size == payload.size() && host.readGuest(src, payload.data(), payload.size()) &&
               host.writeIopMemory(dst, payload.data(), payload.size());
    });

    constexpr ps2sdk::u32 descriptor = 0x100u;
    constexpr ps2sdk::u32 source = 0x200u;
    constexpr ps2sdk::u32 destination = 0x300u;
    constexpr std::array<ps2sdk::u8, 16> expected{
        0x50, 0x53, 0x32, 0x53, 0x49, 0x46, 0x44, 0x4D,
        0x41, 0x42, 0x52, 0x49, 0x44, 0x47, 0x45, 0x21
    };
    if (!ee.LoadBuffer(source, expected.data(), expected.size())) return 1;
    ee.Write32(descriptor + 0u, source);
    ee.Write32(descriptor + 4u, destination);
    ee.Write32(descriptor + 8u, static_cast<ps2sdk::u32>(expected.size()));
    ee.Write32(descriptor + 12u, 0u);
    ee.SetGprU32(4, descriptor);
    ee.SetGprU32(5, 1u);

    const auto result = syscalls.Dispatch(ee, 0x80010000u, 0x77u);
    std::array<ps2sdk::u8, 16> actual{};
    if (!result.handled || ee.GetGprU32(2) != 1u ||
        !host.readIopMemory(destination, actual.data(), actual.size()) || actual != expected ||
        syscalls.LastSifDmaSummary().find("DMA_COPY_OK") == std::string::npos) {
        std::cerr << "FAIL: sceSifSetDma did not copy EE guest bytes into upstream IOP RAM\n";
        return 1;
    }
    std::cout << "PASS: sceSifSetDma syscall dispatch copies EE guest data into upstream IOP RAM\n";
    return 0;
}
