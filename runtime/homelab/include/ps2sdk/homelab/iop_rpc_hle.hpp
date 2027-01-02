#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/homelab/disc_session.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/iop/irx_loader.hpp"
#include "ps2sdk/types.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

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

struct IopRpcBackendResult {
    bool handled = false;
    bool completion_ready = false;
    u32 result_address = 0;
    std::string summary;
    // Preserve the upstream distinction between ordinary completion and
    // NOWAIT completion. A handled RPC is not automatically a completion.
    bool signal_completion = false;
    bool signal_nowait_completion = false;
};


// Lightweight, honest IOP RPC HLE router for PS2-ELF-Recomp-SDK Homebrew Lab.
// When DiscSession + IopRuntime + IrxLoader are attached, LOADFILE resolves real
// IRX modules from the open ISO/BIN image, maps SHF_ALLOC sections into 2 MiB IOP
// RAM, and applies MIPS relocations. Without them, LOADFILE reports unsupported
// honestly instead of fabricating a module ID.
class IopRpcHle {
public:
    static constexpr u32 kDefaultEeRamSize = 32u * 1024u * 1024u;
    static constexpr u32 kIopHeapBase      = 0x00100000u;

    IopRpcHle() { Reset(); }

    using ModuleLoadCallback = std::function<bool(std::string_view, std::span<const u8>, u32*, std::string*)>;
    using RpcBindCallback = std::function<bool(u32)>;
    using RpcDispatchCallback = std::function<IopRpcBackendResult(
        u32, u32, u32, u32, u32, u32, u32, u32, u32, u32)>;

    void AttachDiscSession(DiscSession* disc) noexcept { disc_ = disc; }
    void SetModuleLoadCallback(ModuleLoadCallback callback) { module_load_callback_ = std::move(callback); }
    void SetRpcBindCallback(RpcBindCallback callback) { rpc_bind_callback_ = std::move(callback); }
    void SetRpcDispatchCallback(RpcDispatchCallback callback) { rpc_dispatch_callback_ = std::move(callback); }
    [[nodiscard]] bool HasModuleLoadBackend() const noexcept {
        return static_cast<bool>(module_load_callback_) || (iop_ != nullptr && irx_loader_ != nullptr);
    }
    void AttachIopLoader(iop::IopRuntime* iop, iop::IrxLoader* loader) noexcept {
        iop_ = iop;
        irx_loader_ = loader;
    }

    void Reset() {
        server_to_sid_.clear();
        iop_heap_cursor_ = kIopHeapBase;
        bind_count_ = 0;
        call_count_ = 0;
        unsupported_call_count_ = 0;
        loaded_module_count_ = 0;
        loadfile_request_count_ = 0;
        loadfile_success_count_ = 0;
        loadfile_failure_count_ = 0;
        last_loadfile_path_.clear();
        last_loadfile_error_.clear();
        last_sid_ = 0;
        last_fno_ = 0;
        last_summary_.clear();
    }

    // Loads and relocates a real IRX ELF32 image from the attached DiscSession into IOP RAM.
    bool LoadModuleFromDisc(std::string_view ps2_path, u32* out_mod_id = nullptr,
                            iop::IrxModuleRecord* out_record = nullptr,
                            std::string* error = nullptr) {
        if (disc_ == nullptr || !disc_->IsOpen()) {
            if (error != nullptr) *error = "No open ISO/BIN disc session attached";
            return false;
        }
        if (!module_load_callback_ && (iop_ == nullptr || irx_loader_ == nullptr)) {
            if (error != nullptr) *error = "No IOP module loader callback or SDK IOP runtime / IRX loader attached";
            return false;
        }
        std::vector<u8> irx_bytes;
        if (!disc_->ReadFile(ps2_path, irx_bytes, error)) {
            return false;
        }
        return LoadModuleBytes(DiscSession::NormalizePs2Path(ps2_path), irx_bytes,
                               out_mod_id, out_record, error);
    }

    // Loads and relocates a real IRX ELF32 byte buffer into the attached IopRuntime.
    bool LoadModuleBytes(std::string_view name, std::span<const u8> irx_bytes,
                         u32* out_mod_id = nullptr,
                         iop::IrxModuleRecord* out_record = nullptr,
                         std::string* error = nullptr) {
        if (module_load_callback_) {
            u32 module_id = 0u;
            std::string callback_error;
            if (!module_load_callback_(name, irx_bytes, &module_id, &callback_error)) {
                if (error != nullptr) *error = callback_error.empty()
                    ? "Attached IOP module loader rejected the IRX image" : callback_error;
                return false;
            }
            ++loaded_module_count_;
            if (out_mod_id != nullptr) *out_mod_id = module_id;
            if (out_record != nullptr) {
                *out_record = iop::IrxModuleRecord{};
                out_record->name = std::string(name);
            }
            last_summary_ = "LOADFILE OK " + std::string(name) +
                            " upstream_module_id=" + std::to_string(module_id);
            if (error != nullptr) error->clear();
            return true;
        }
        if (iop_ == nullptr || irx_loader_ == nullptr) {
            if (error != nullptr) *error = "No IOP module loader callback or SDK IOP runtime / IRX loader attached";
            return false;
        }
        iop::IrxModuleRecord rec;
        if (!irx_loader_->LoadFromMemory(*iop_, std::string(name), irx_bytes, &rec, error)) {
            return false;
        }
        ++loaded_module_count_;
        const u32 mod_id = static_cast<u32>(irx_loader_->Modules().size());
        if (out_mod_id != nullptr) *out_mod_id = mod_id;
        if (out_record != nullptr) *out_record = rec;
        last_summary_ = "LOADFILE OK " + rec.name +
                        " id=" + std::to_string(mod_id) +
                        " base=0x" + ToHex(rec.base_addr) +
                        " relocs=" + std::to_string(rec.relocations_applied);
        return true;
    }

    IopRpcCallResult HandleBind(ee::EeRuntime& ee, u32 cli, u32 sid) {
        IopRpcCallResult res;
        if (cli == 0u || (cli & 3u) != 0u) return res;
        const u32 cli_phys = cli & 0x01FFFFFFu;
        if (cli_phys + 0x28u > kDefaultEeRamSize) return res;

        if (rpc_bind_callback_ && sid != kSidLoadFile && !rpc_bind_callback_(sid)) {
            ee.Write32(cli + 0x24u, 0u);
            res.sema_to_signal = ee.Read32(cli + 0x08u);
            res.handled = true;
            res.supported = false;
            ++bind_count_;
            last_sid_ = sid;
            last_fno_ = 0u;
            last_summary_ = std::string("BIND rejected by upstream IOP: ") + LookupSifSidName(sid) +
                            "(0x" + ToHex(sid) + ")";
            res.summary = " -> BIND_REJECTED(upstream IOP has no service)";
            return res;
        }

        const u32 srv_handle = 0x80010000u | (sid & 0xFFFFu);
        server_to_sid_[srv_handle] = sid;
        ee.Write32(cli + 0x24u, srv_handle);
        res.sema_to_signal = ee.Read32(cli + 0x08u);
        res.handled = true;
        res.supported = true;
        ++bind_count_;
        last_sid_ = sid;
        last_fno_ = 0;
        last_summary_ = std::string("BIND ") + LookupSifSidName(sid) +
                        "(0x" + ToHex(sid) + ") srv=0x" + ToHex(srv_handle);
        res.summary = " -> BIND_OK(srv=0x" + ToHex(srv_handle) + ")";
        return res;
    }

    IopRpcCallResult HandleCall(ee::EeRuntime& ee, u32 d_src, u32 ext_send_buf = 0u, u32 ext_send_size = 0u) {
        IopRpcCallResult res;
        if (d_src == 0u || (d_src & 0x01FFFFFFu) + 0x40u > kDefaultEeRamSize) return res;

        // SifRpcCallPkt layout (after 16-byte SifCmdHeader):
        // +0x10 rec_id, +0x14 pkt_addr, +0x18 rpc_id, +0x1C client,
        // +0x20 rpc_number, +0x24 send_size, +0x28 receive, +0x2C rsize, +0x30 rmode, +0x34 server
        const u32 rec_id = ee.Read32(d_src + 0x10u);
        const u32 cli = ee.Read32(d_src + 0x1Cu);
        const u32 fno = ee.Read32(d_src + 0x20u);
        const u32 send_size = ee.Read32(d_src + 0x24u);
        const u32 recv = ee.Read32(d_src + 0x28u);
        const u32 rsize = ee.Read32(d_src + 0x2Cu);
        const u32 rmode = ee.Read32(d_src + 0x30u);
        const u32 srv = ee.Read32(d_src + 0x34u);

        u32 sid = 0u;
        if (const auto it = server_to_sid_.find(srv); it != server_to_sid_.end()) {
            sid = it->second;
        }
        const bool valid_recv = (recv != 0u && (recv & 3u) == 0u && (recv & 0x01FFFFFFu) + 4u <= kDefaultEeRamSize);

        // A valid LOADFILE RPC must always complete its transport transaction,
        // even when the disc/backend/path/module is unavailable. Returning
        // handled=false here leaves the EE client blocked on its completion
        // semaphore forever. Report the operation error in the receive buffer
        // while distinguishing it from a successfully loaded module.
        const auto finish_loadfile_error = [&](const std::string& reason) {
            if (valid_recv && rsize >= 4u) ee.Write32(recv, 0xFFFFFFFFu);
            if (cli != 0u && (cli & 3u) == 0u &&
                (cli & 0x01FFFFFFu) + 0x10u <= kDefaultEeRamSize) {
                res.sema_to_signal = ee.Read32(cli + 0x08u);
            }
            res.handled = true;
            res.supported = false;
            ++call_count_;
            ++unsupported_call_count_;
            last_sid_ = sid;
            last_fno_ = fno;
            last_summary_ = "LOADFILE ERROR fno=0x" + ToHex(fno) + " (" + reason + ")";
            res.summary = " -> LOADFILE_ERROR(" + reason + ")";
            return res;
        };

        // LOADFILE: use real DiscSession + IopRuntime + IrxLoader when attached.
        // Never fabricate a module ID when backends are absent or loading fails.
        if (sid == kSidLoadFile) {
            // fno=0xFF is the LOADFILE RPC init/sync/status handshake (no module path payload).
            if (fno == 0xFFu) {
                if (valid_recv && rsize >= 4u) {
                    ee.Write32(recv + 0x00u, 0u);
                }
                if (cli != 0u && (cli & 3u) == 0u && (cli & 0x01FFFFFFu) + 0x10u <= kDefaultEeRamSize) {
                    res.sema_to_signal = ee.Read32(cli + 0x08u);
                }
                res.handled = true;
                res.supported = true;
                ++call_count_;
                last_sid_ = sid;
                last_fno_ = fno;
                last_summary_ = "CALL LOADFILE(0x80000006) fno=0x000000ff handshake"
                                " send_sz=" + std::to_string(send_size) +
                                " rsize=" + std::to_string(rsize);
                res.summary = " -> CALL_OK(LOADFILE, fno=0xff handshake)";
                return res;
            }
            if (disc_ == nullptr || !disc_->IsOpen() || !HasModuleLoadBackend()) {
                return finish_loadfile_error("no disc session / IOP module loader attached");
            }
            ++loadfile_request_count_;
            last_loadfile_path_.clear();
            last_loadfile_error_.clear();
            std::string mod_path;
            auto scan_path = [&](u32 addr, u32 avail) {
                const u32 max_scan = std::min<u32>(avail, 128u);
                if (addr == 0u || max_scan == 0u) return;
                if ((addr & 0x01FFFFFFu) + max_scan > kDefaultEeRamSize) return;
                for (u32 i = 0; i < max_scan; ++i) {
                    const char ch = static_cast<char>(ee.Read8(addr + i));
                    if (ch == '\0') break;
                    // A module path is an ASCII string. Reject the whole candidate on
                    // control/non-ASCII bytes instead of silently joining fragments.
                    if (ch < 0x20 || ch > 0x7E) { mod_path.clear(); return; }
                    mod_path.push_back(ch);
                }
            };
            if (ext_send_buf != 0u && ext_send_size > 0u) {
                scan_path(ext_send_buf, ext_send_size);
            }
            if (mod_path.empty() && send_size > 0u) {
                scan_path(d_src + 0x40u, send_size);
            }
            last_loadfile_path_ = mod_path;
            if (mod_path.empty()) {
                ++loadfile_failure_count_;
                last_loadfile_error_ = "empty or invalid module path payload";
                return finish_loadfile_error(last_loadfile_error_);
            }
            u32 mod_id = 0u;
            std::string load_err;
            if (!LoadModuleFromDisc(mod_path, &mod_id, nullptr, &load_err)) {
                ++loadfile_failure_count_;
                last_loadfile_error_ = load_err;
                return finish_loadfile_error(mod_path + ": " + load_err);
            }
            if (valid_recv && rsize >= 4u) {
                ee.Write32(recv + 0x00u, mod_id);
                if (rsize >= 8u && (recv & 0x01FFFFFFu) + 8u <= kDefaultEeRamSize) {
                    ee.Write32(recv + 0x04u, 0u);
                }
            }
            if (cli != 0u && (cli & 3u) == 0u && (cli & 0x01FFFFFFu) + 0x10u <= kDefaultEeRamSize) {
                res.sema_to_signal = ee.Read32(cli + 0x08u);
            }
            res.handled = true;
            res.supported = true;
            ++call_count_;
            ++loadfile_success_count_;
            last_sid_ = sid;
            last_fno_ = fno;
            last_summary_ = "LOADFILE OK " + mod_path + " id=" + std::to_string(mod_id);
            res.summary = " -> LOAD_OK(id=" + std::to_string(mod_id) + ")";
            return res;
        }


        if (rpc_dispatch_callback_ && sid != 0u && srv != 0u) {
            const u32 send_address = (ext_send_buf != 0u && ext_send_size != 0u)
                ? ext_send_buf : d_src + 0x40u;
            const u32 effective_send_size = (ext_send_buf != 0u && ext_send_size != 0u)
                ? ext_send_size : send_size;
            const auto backend = rpc_dispatch_callback_(
                sid, fno, cli, srv, send_address, effective_send_size, recv, rsize,
                rmode, rec_id);
            if (backend.handled) {
                const bool completion_requested = backend.completion_ready &&
                    (backend.signal_completion || backend.signal_nowait_completion);
                if (completion_requested && cli != 0u && (cli & 3u) == 0u &&
                    (cli & 0x01FFFFFFu) + 0x10u <= kDefaultEeRamSize) {
                    res.sema_to_signal = ee.Read32(cli + 0x08u);
                }
                res.handled = true;
                res.supported = true;
                ++call_count_;
                last_sid_ = sid;
                last_fno_ = fno;
                last_summary_ = backend.summary.empty()
                    ? (std::string("UPSTREAM RPC ") + LookupSifSidName(sid) +
                       " fno=0x" + ToHex(fno)) : backend.summary;
                res.summary = " -> UPSTREAM_RPC_OK(" + std::string(LookupSifSidName(sid)) + ")";
                return res;
            }
        }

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

        if (sid == kSidIopHeap) {
            const u32 ptr = iop_heap_cursor_;
            iop_heap_cursor_ = (iop_heap_cursor_ + 0x10000u) & ~0xFFFu;
            ee.Write32(recv + 0x00u, ptr);
        } else if (sid == kSidCdInit || sid == kSidCdScmd) {
            ee.Write32(recv + 0x00u, (disc_ != nullptr && disc_->IsOpen()) ? 1u : 0u);
        } else if (sid == kSidPadMan || sid == kSidPadManAlt) {
            ee.Write32(recv + 0x00u, 1u);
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
    [[nodiscard]] u64 LoadedModuleCount() const noexcept { return loaded_module_count_; }
    [[nodiscard]] u64 LoadFileRequestCount() const noexcept { return loadfile_request_count_; }
    [[nodiscard]] u64 LoadFileSuccessCount() const noexcept { return loadfile_success_count_; }
    [[nodiscard]] u64 LoadFileFailureCount() const noexcept { return loadfile_failure_count_; }
    [[nodiscard]] const std::string& LastLoadFilePath() const noexcept { return last_loadfile_path_; }
    [[nodiscard]] const std::string& LastLoadFileError() const noexcept { return last_loadfile_error_; }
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

    DiscSession* disc_ = nullptr;
    iop::IopRuntime* iop_ = nullptr;
    iop::IrxLoader* irx_loader_ = nullptr;
    ModuleLoadCallback module_load_callback_;
    RpcBindCallback rpc_bind_callback_;
    RpcDispatchCallback rpc_dispatch_callback_;
    std::unordered_map<u32, u32> server_to_sid_;
    u32 iop_heap_cursor_ = kIopHeapBase;
    u64 bind_count_ = 0;
    u64 call_count_ = 0;
    u64 unsupported_call_count_ = 0;
    u64 loaded_module_count_ = 0;
    u64 loadfile_request_count_ = 0;
    u64 loadfile_success_count_ = 0;
    u64 loadfile_failure_count_ = 0;
    std::string last_loadfile_path_;
    std::string last_loadfile_error_;
    u32 last_sid_ = 0;
    u32 last_fno_ = 0;
    std::string last_summary_;
};

}  // namespace ps2sdk::homelab
