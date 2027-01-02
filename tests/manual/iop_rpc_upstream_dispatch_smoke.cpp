#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/homelab/iop_rpc_hle.hpp"

#include <cstdint>
#include <iostream>

int main() {
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::homelab::IopRpcHle rpc;
    constexpr ps2sdk::u32 client = 0x2000u;
    constexpr ps2sdk::u32 packet = 0x1000u;
    constexpr ps2sdk::u32 receive = 0x3000u;
    constexpr ps2sdk::u32 sid = ps2sdk::homelab::kSidLibSd;
    constexpr ps2sdk::u32 server = 0x80010000u | (sid & 0xFFFFu);

    ee.Write32(client + 0x08u, 7u); // completion semaphore ID
    rpc.SetRpcBindCallback([](ps2sdk::u32 requested_sid) {
        return requested_sid == ps2sdk::homelab::kSidLibSd;
    });
    bool dispatched = false;
    unsigned dispatch_count = 0u;
    rpc.SetRpcDispatchCallback([&](ps2sdk::u32 requested_sid, ps2sdk::u32 function,
                                   ps2sdk::u32 requested_client, ps2sdk::u32 requested_server,
                                   ps2sdk::u32 send_address, ps2sdk::u32 send_size,
                                   ps2sdk::u32 receive_address, ps2sdk::u32 receive_size,
                                   ps2sdk::u32 mode, ps2sdk::u32 token) {
        dispatched = true;
        ++dispatch_count;
        if (requested_sid != sid || function != 3u || requested_client != client ||
            requested_server != server || send_address != packet + 0x40u || send_size != 4u ||
            receive_address != receive || receive_size != 4u || mode != 0x55u || token != 0xAABBCCDDu) {
            return ps2sdk::homelab::IopRpcBackendResult{};
        }
        ee.Write32(receive_address, 0x12345678u);
        ps2sdk::homelab::IopRpcBackendResult result{};
        result.handled = true;
        result.completion_ready = true;
        result.result_address = receive_address;
        result.summary = "test upstream RPC";
        result.signal_completion = true;
        return result;
    });

    const auto bind = rpc.HandleBind(ee, client, sid);
    if (!bind.handled || !bind.supported || ee.Read32(client + 0x24u) != server) {
        std::cerr << "FAIL: upstream RPC bind registration\n";
        return 1;
    }
    ee.Write32(packet + 0x10u, 0xAABBCCDDu);
    ee.Write32(packet + 0x1Cu, client);
    ee.Write32(packet + 0x20u, 3u);
    ee.Write32(packet + 0x24u, 4u);
    ee.Write32(packet + 0x28u, receive);
    ee.Write32(packet + 0x2Cu, 4u);
    ee.Write32(packet + 0x30u, 0x55u);
    ee.Write32(packet + 0x34u, server);
    const auto call = rpc.HandleCall(ee, packet);
    if (!dispatched || dispatch_count != 1u || !call.handled || !call.supported || call.sema_to_signal != 7u ||
        ee.Read32(receive) != 0x12345678u || rpc.CallCount() != 1u) {
        std::cerr << "FAIL: upstream RPC dispatch/reply/completion propagation\n";
        return 2;
    }

    // A backend may handle a request without requesting a guest completion.
    // Do not signal the client semaphore merely because handled=true.
    rpc.SetRpcDispatchCallback([&](ps2sdk::u32, ps2sdk::u32, ps2sdk::u32,
                                   ps2sdk::u32, ps2sdk::u32, ps2sdk::u32,
                                   ps2sdk::u32, ps2sdk::u32, ps2sdk::u32, ps2sdk::u32) {
        ps2sdk::homelab::IopRpcBackendResult result{};
        result.handled = true;
        result.completion_ready = true;
        result.result_address = receive;
        return result;
    });
    const auto no_completion = rpc.HandleCall(ee, packet);
    if (!no_completion.handled || no_completion.sema_to_signal != 0u) {
        std::cerr << "FAIL: handled RPC incorrectly signalled completion without backend request\n";
        return 3;
    }

    rpc.SetRpcBindCallback([](ps2sdk::u32) { return false; });
    const auto rejected = rpc.HandleBind(ee, client, 0xDEADBEEFu);
    if (!rejected.handled || rejected.supported || ee.Read32(client + 0x24u) != 0u) {
        std::cerr << "FAIL: unsupported upstream RPC service was not rejected\n";
        return 4;
    }

    // LOADFILE is a synchronous RPC transaction. If its disc/loader backend is
    // unavailable, the guest must receive an error status and completion signal
    // rather than blocking forever on its client semaphore.
    ps2sdk::homelab::IopRpcHle loadfile_rpc;
    constexpr ps2sdk::u32 loadfile_sid = ps2sdk::homelab::kSidLoadFile;
    constexpr ps2sdk::u32 loadfile_client = 0x4000u;
    constexpr ps2sdk::u32 loadfile_packet = 0x5000u;
    constexpr ps2sdk::u32 loadfile_receive = 0x6000u;
    ee.Write32(loadfile_client + 0x08u, 9u);
    const auto loadfile_bind = loadfile_rpc.HandleBind(ee, loadfile_client, loadfile_sid);
    const ps2sdk::u32 loadfile_server = ee.Read32(loadfile_client + 0x24u);
    if (!loadfile_bind.handled || !loadfile_bind.supported || loadfile_server == 0u) {
        std::cerr << "FAIL: LOADFILE bind setup\n";
        return 5;
    }
    ee.Write32(loadfile_packet + 0x10u, 0x11223344u);
    ee.Write32(loadfile_packet + 0x1Cu, loadfile_client);
    ee.Write32(loadfile_packet + 0x20u, 1u);
    ee.Write32(loadfile_packet + 0x24u, 0u);
    ee.Write32(loadfile_packet + 0x28u, loadfile_receive);
    ee.Write32(loadfile_packet + 0x2Cu, 4u);
    ee.Write32(loadfile_packet + 0x30u, 0u);
    ee.Write32(loadfile_packet + 0x34u, loadfile_server);
    ee.Write32(loadfile_receive, 0u);
    const auto loadfile_failed = loadfile_rpc.HandleCall(ee, loadfile_packet);
    if (!loadfile_failed.handled || loadfile_failed.supported ||
        loadfile_failed.sema_to_signal != 9u || ee.Read32(loadfile_receive) != 0xFFFFFFFFu ||
        loadfile_rpc.CallCount() != 1u || loadfile_rpc.UnsupportedCallCount() != 1u) {
        std::cerr << "FAIL: unavailable LOADFILE backend did not return an error and complete the EE request\n";
        return 6;
    }
    std::cout << "PASS: upstream RPC dispatch exactly once, guest-buffer reply visibility, completion propagation, and LOADFILE error completion\n";
    return 0;
}
