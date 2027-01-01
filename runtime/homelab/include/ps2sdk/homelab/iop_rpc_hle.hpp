#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/types.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace ps2sdk::homelab {

// Documented PS2 SIF RPC Command IDs (PS2SDK sifcmd.h / sifrpc.h)
inline constexpr u32 kSifCmdChangeSaddr = 0x80000000u;
inline constexpr u32 kSifCmdSetSreg     = 0x80000001u;
inline constexpr u32 kSifCmdInitCmd     = 0x80000002u;
inline constexpr u32 kSifCmdResetIop    = 0x80000003u;
inline constexpr u32 kSifCmdBindRpc     = 0x80000009u;
inline constexpr u32 kSifCmdCallRpc     = 0x8000000Au;

// Standard PS2 IOP RPC Service IDs (SIDs)
inline constexpr u32 kSidFileIo    = 0x80000001u;
inline constexpr u32 kSidIopHeap   = 0x80000003u;
inline constexpr u32 kSidLoadFile  = 0x80000006u;
inline constexpr u32 kSidPadMan    = 0x80000100u;
inline constexpr u32 kSidPadManAlt = 0x80000101u;
inline constexpr u32 kSidMcMan     = 0x80000400u;
inline constexpr u32 kSidCdInit    = 0x80000592u;
inline constexpr u32 kSidCdNcmd    = 0x80000593u;
inline constexpr u32 kSidCdScmd    = 0x80000595u;
inline constexpr u32 kSidCdSearch  = 0x80000597u;
inline constexpr u32 kSidLibSd     = 0x80000701u;
inline constexpr u32 kSidLibSdAlt  = 0x80000704u;

inline const char* LookupSifSidName(u32 sid) noexcept {
    switch (sid) {
        case kSidFileIo:    return "FILEIO";
        case kSidIopHeap:   return "IOPHEAP";
        case kSidLoadFile:  return "LOADFILE";
        case kSidPadMan:
        case kSidPadManAlt: return "PADMAN";
        case kSidMcMan:     return "MCMAN";
        case kSidCdInit:    return "CDVD_INIT";
        case kSidCdNcmd:    return "CDVD_NCMD";
        case kSidCdScmd:    return "CDVD_SCMD";
        case kSidCdSearch:  return "CDVD_SEARCH";
        case kSidLibSd:
        case kSidLibSdAlt:  return "LIBSD";
        default:            return "UNKNOWN_SID";
    }
}

struct IopRpcCallResult {
    bool handled = false;
    bool supported = false;
    u32 sema_to_signal = 0;
    std::string summary;
};

// Lightweight, honest IOP RPC HLE router for PS2-ELF-Recomp-SDK Homebrew Lab.
// Tracks real bound SIDs, routes SIF_CMD_CALL_RPC for standard BIOS/OS services
// (LOADFILE, IOPHEAP, CDVD status/disk type, PADMAN), and logs unknown RPCs cleanly.
class IopRpcHle {
public:
    static constexpr u32 kDefaultEeRamSize = 32u * 1024u * 1024u;
    static constexpr u32 kIopHeapBase      = 0x00100000u;

    IopRpcHle() { Reset(); }

    void Reset() {
        server_to_sid_.clear();
        iop_heap_cursor_ = kIopHeapBase;
        bind_count_ = 0;
        call_count_ = 0;
        unsupported_call_count_ = 0;
        last_sid_ = 0;
        last_fno_ = 0;
        last_summary_.clear();
    }

    IopRpcCallResult HandleBind(ee::EeRuntime& ee, u32 cli, u32 sid) {
        IopRpcCallResult res;
        if (cli == 0u || (cli & 3u) != 0u) return res;
        const u32 cli_phys = cli & 0x01FFFFFFu;
        if (cli_phys + 0x28u > kDefaultEeRamSize) return res;

        const u32 srv_handle = 0x80010000u | (sid & 0xFFFFu);
        server_to_sid_[srv_handle] = sid;
        ee.Write32(cli + 0x24u, srv_handle);
        res.sema_to_signal = ee.Read32(cli + 0x08u);
        res.handled = true;
        ++bind_count_;
        last_sid_ = sid;
        last_fno_ = 0;
        last_summary_ = std::string("BIND ") + LookupSifSidName(sid) +
                        "(0x" + ToHex(sid) + ") srv=0x" + ToHex(srv_handle);
        res.summary = " -> BIND_OK(srv=0x" + ToHex(srv_handle) + ")";
        return res;
    }

    IopRpcCallResult HandleCall(ee::EeRuntime& ee, u32 d_src) {
        IopRpcCallResult res;
        if (d_src == 0u || (d_src & 0x01FFFFFFu) + 0x40u > kDefaultEeRamSize) return res;

        // SifRpcCallPkt layout (after 16-byte SifCmdHeader):
        // +0x10 rec_id, +0x14 pkt_addr, +0x18 rpc_id, +0x1C client,
        // +0x20 rpc_number, +0x24 send_size, +0x28 receive, +0x2C rsize, +0x30 rmode, +0x34 server
        const u32 cli = ee.Read32(d_src + 0x1Cu);
        const u32 fno = ee.Read32(d_src + 0x20u);
        const u32 recv = ee.Read32(d_src + 0x28u);
        const u32 rsize = ee.Read32(d_src + 0x2Cu);
        const u32 srv = ee.Read32(d_src + 0x34u);

        u32 sid = 0u;
        if (const auto it = server_to_sid_.find(srv); it != server_to_sid_.end()) {
            sid = it->second;
        }
        const bool valid_recv = (recv != 0u && (recv & 3u) == 0u && (recv & 0x01FFFFFFu) + 4u <= kDefaultEeRamSize);

        // LOADFILE requires a real IOP module loader, IOP address space, module
        // image relocation and the service's exact RPC ABI. Returning a made-up
        // module ID / zero status here falsely reports success and lets the guest
        // continue with an unloaded module. Reject it explicitly until that path
        // exists; the caller will retain the request in telemetry rather than
        // receiving fabricated output.
        if (sid == kSidLoadFile) {
            ++unsupported_call_count_;
            last_sid_ = sid;
            last_fno_ = fno;
            last_summary_ = std::string("UNSUPPORTED CALL LOADFILE fno=0x") + ToHex(fno) +
                            " (IOP module loader not implemented)";
            res.summary = " -> CALL_UNSUPPORTED(LOADFILE; no fabricated module result)";
            return res;
        }

        // Unknown / unimplemented services must not be acknowledged with a
        // fabricated zero result. Only the explicitly listed HLE stubs below
        // are acknowledged; they remain compatibility stubs, not full services.
        const bool known_stub = sid == kSidIopHeap || sid == kSidCdInit ||
                                sid == kSidCdScmd || sid == kSidPadMan ||
                                sid == kSidPadManAlt;
        if (!known_stub || !valid_recv || rsize < 4u) {
            ++unsupported_call_count_;
            last_sid_ = sid;
            last_fno_ = fno;
            last_summary_ = std::string("UNSUPPORTED CALL ") + LookupSifSidName(sid) +
                            " fno=0x" + ToHex(fno);
            res.summary = std::string(" -> CALL_UNSUPPORTED(") + LookupSifSidName(sid) + ")";
            return res;
        }

        if (valid_recv && rsize >= 4u) {
            if (sid == kSidIopHeap) {
                const u32 ptr = iop_heap_cursor_;
                iop_heap_cursor_ = (iop_heap_cursor_ + 0x10000u) & ~0xFFFu;
                ee.Write32(recv + 0x00u, ptr);
            } else if (sid == kSidCdInit || sid == kSidCdScmd) {
                // Report ready disc status / PS2 DVD type (0x14)
                ee.Write32(recv + 0x00u, 1u);
            } else if (sid == kSidPadMan || sid == kSidPadManAlt) {
                ee.Write32(recv + 0x00u, 1u);
            }
        }

        if (cli != 0u && (cli & 3u) == 0u && (cli & 0x01FFFFFFu) + 0x10u <= kDefaultEeRamSize) {
            res.sema_to_signal = ee.Read32(cli + 0x08u);
        }
        res.handled = true;
        res.supported = true;
        ++call_count_;
        last_sid_ = sid;
        last_fno_ = fno;
        last_summary_ = std::string("CALL ") + LookupSifSidName(sid) +
                        "(0x" + ToHex(sid) + ") fno=0x" + ToHex(fno) +
                        " recv=0x" + ToHex(recv);
        res.summary = std::string(" -> CALL_OK(") + LookupSifSidName(sid) +
                      ", fno=0x" + ToHex(fno) + ")";
        return res;
    }

    [[nodiscard]] u64 BindCount() const noexcept { return bind_count_; }
    [[nodiscard]] u64 CallCount() const noexcept { return call_count_; }
    [[nodiscard]] u64 UnsupportedCallCount() const noexcept { return unsupported_call_count_; }
    [[nodiscard]] u32 LastSid() const noexcept { return last_sid_; }
    [[nodiscard]] u32 LastFno() const noexcept { return last_fno_; }
    [[nodiscard]] const std::string& LastSummary() const noexcept { return last_summary_; }

private:
    static std::string ToHex(u32 v) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string s(8, '0');
        for (int i = 7; i >= 0; --i) {
            s[static_cast<std::size_t>(i)] = kHex[v & 0xFu];
            v >>= 4;
        }
        return s;
    }

    std::unordered_map<u32, u32> server_to_sid_;
    u32 iop_heap_cursor_ = kIopHeapBase;
    u64 bind_count_ = 0;
    u64 call_count_ = 0;
    u64 unsupported_call_count_ = 0;
    u32 last_sid_ = 0;
    u32 last_fno_ = 0;
    std::string last_summary_;
};

}  // namespace ps2sdk::homelab
