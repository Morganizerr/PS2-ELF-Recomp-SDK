#pragma once

#include "ps2sdk/types.hpp"

#include <functional>
#include <unordered_map>

namespace ps2sdk::sif {

struct SifRpcPacket {
    u32 sid = 0;       // Server ID
    u32 rpc_num = 0;   // RPC function number
    GuestAddress send_buf = 0;
    u32 send_size = 0;
    GuestAddress recv_buf = 0;
    u32 recv_size = 0;
};

class SifInterface {
public:
    using RpcHandler = std::function<bool(const SifRpcPacket&)>;

    void RegisterRpcServer(u32 sid, RpcHandler handler) {
        servers_[sid] = std::move(handler);
    }

    bool CallRpc(const SifRpcPacket& pkt) const {
        const auto it = servers_.find(pkt.sid);
        if (it == servers_.end() || !it->second) return false;
        return it->second(pkt);
    }

private:
    std::unordered_map<u32, RpcHandler> servers_;
};

}  // namespace ps2sdk::sif
