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

struct SifCmdPacket {
    u32 cid = 0;       // Command ID
    GuestAddress addr = 0;
    u32 size = 0;
};

class SifInterface {
public:
    using RpcHandler = std::function<bool(const SifRpcPacket&)>;
    using CmdHandler = std::function<void(const SifCmdPacket&)>;

    void RegisterRpcServer(u32 sid, RpcHandler handler) {
        servers_[sid] = std::move(handler);
    }

    void RegisterCmdHandler(u32 cid, CmdHandler handler) {
        cmds_[cid] = std::move(handler);
    }

    bool CallRpc(const SifRpcPacket& pkt) {
        ++rpc_calls_;
        const auto it = servers_.find(pkt.sid);
        if (it == servers_.end() || !it->second) {
            ++rpc_misses_;
            return false;
        }
        return it->second(pkt);
    }

    bool DispatchCmd(const SifCmdPacket& pkt) {
        ++cmd_calls_;
        const auto it = cmds_.find(pkt.cid);
        if (it == cmds_.end() || !it->second) return false;
        it->second(pkt);
        return true;
    }

    [[nodiscard]] u64 RpcCalls() const noexcept { return rpc_calls_; }
    [[nodiscard]] u64 RpcMisses() const noexcept { return rpc_misses_; }
    [[nodiscard]] u64 CmdCalls() const noexcept { return cmd_calls_; }
    [[nodiscard]] std::size_t ServerCount() const noexcept { return servers_.size(); }

private:
    std::unordered_map<u32, RpcHandler> servers_;
    std::unordered_map<u32, CmdHandler> cmds_;
    u64 rpc_calls_ = 0;
    u64 rpc_misses_ = 0;
    u64 cmd_calls_ = 0;
};

}  // namespace ps2sdk::sif
