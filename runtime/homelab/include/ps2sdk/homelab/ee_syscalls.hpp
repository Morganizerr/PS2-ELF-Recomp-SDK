#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/homelab/iop_rpc_hle.hpp"
#include "ps2sdk/types.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

namespace ps2sdk::homelab {

struct SyscallResult {
    bool handled = false;
    const char* name = "UNKNOWN";
};

struct EeThreadEntry {
    u32 id = 0;
    u32 entry = 0;
    u32 stack = 0;
    u32 stack_size = 0;
    u32 gp = 0;
    i32 priority = 0;
    u32 attr = 0;
    bool running = false;
};

struct EeSemaEntry {
    u32 id = 0;
    i32 count = 0;
    i32 max_count = 1;
    u32 attr = 0;
};

struct EeIntcHandlerEntry {
    i32 id = 0;
    u32 cause = 0;
    u32 handler = 0;
    u32 arg = 0;
};

// Standard PS2 Emotion Engine Kernel SYSCALL dispatcher (adapted from documented PS2 EE ABI).
// Handles core boot, thread, semaphore, heap, cache, GS IMR, INTC/DMAC, and SIF syscalls.
// Unknown syscalls are reported honestly as unhandled without silent NOP success.
class EeSyscallDispatcher {
public:
    using LogCallback = std::function<void(const std::string& category, const std::string& message)>;
    using IntcMaskCallback = std::function<void(u32 bit, bool enable)>;
    using ExitCallback = std::function<void(i32 exit_code)>;
    using SifDmaCallback = std::function<bool(u32 source, u32 destination, u32 size)>;

    static constexpr u32 kDefaultEeRamSize = 32u * 1024u * 1024u;  // 32 MB
    static constexpr u32 kDefaultHeapBase  = 0x00200000u;
    static constexpr u32 kDefaultHeapEnd   = 0x01F00000u;

    EeSyscallDispatcher() { Reset(); }

    void Reset() {
        threads_.clear();
        semas_.clear();
        intc_handlers_.clear();
        dmac_handlers_.clear();
        sif_regs_.clear();
        // Default PS2 EE/IOP BIOS boot handshake state (prevents infinite SifGetReg wait loops)
        sif_regs_[0x4u] = 0x00070000u;         // SIF_REG_SMFLG: SIFINIT | CMDINIT | BOOTEND
        sif_regs_[0x80000000u] = 0u;           // SIF_REG_MAINADDR
        sif_regs_[0x80000001u] = 0u;           // SIF_REG_SUBADDR
        sif_regs_[0x80000002u] = 0u;           // SIF_REG_MSCOM
        last_sif_get_reg_ = 0u;
        last_sif_dma_summary_.clear();
        last_unhandled_summary_.clear();
        pending_sif0_init_reply_ = false;
        iop_rpc_.Reset();
        next_thread_id_ = 2;
        next_sema_id_ = 1;
        next_handler_id_ = 1;
        current_thread_id_ = 1;
        heap_base_ = kDefaultHeapBase;
        heap_end_ = kDefaultHeapEnd;
        intc_mask_ = 0;
        dmac_mask_ = 0;
        gs_imr_ = 0x0000FF00u;
        vsync_flag_ptr_ = 0;
        vsync_time_ptr_ = 0;
        memory_mode_ = 0;
        last_exit_code_ = 0;
        exited_ = false;
        handled_count_ = 0;
        unhandled_count_ = 0;
        last_syscall_name_ = "none";
        last_syscall_id_ = 0;
    }

    void SetLogCallback(LogCallback cb) { log_cb_ = std::move(cb); }
    void SetIntcMaskCallback(IntcMaskCallback cb) { intc_mask_cb_ = std::move(cb); }
    void SetExitCallback(ExitCallback cb) { exit_cb_ = std::move(cb); }
    void SetSifDmaCallback(SifDmaCallback cb) { sif_dma_cb_ = std::move(cb); }

    static constexpr u32 NormalizeSyscallId(u32 raw_id) noexcept {
        // PS2 interrupt-safe syscalls are encoded as negative numbers (e.g. -0x1A, -0x79).
        const i32 s = static_cast<i32>(raw_id);
        return (s < 0) ? static_cast<u32>(-s) : raw_id;
    }

    SyscallResult Dispatch(ee::EeRuntime& ee, GuestAddress pc, u32 raw_syscall_id) {
        const u32 id = NormalizeSyscallId(raw_syscall_id);
        const u32 a0 = ee.GetGprU32(4);
        const u32 a1 = ee.GetGprU32(5);
        const u32 a2 = ee.GetGprU32(6);
        const u32 a3 = ee.GetGprU32(7);
        last_syscall_id_ = raw_syscall_id;

        auto finish = [&](const char* name, u32 ret_v0, bool update_v0 = true) -> SyscallResult {
            if (update_v0) ee.SetGprU32(2, ret_v0);
            last_syscall_name_ = name;
            ++handled_count_;
            return SyscallResult{true, name};
        };

        switch (id) {
            case 0x01:  // ResetEE
                return finish("ResetEE", 0);
            case 0x02:  // SetGsCrt(interlace, mode, field)
                Log("SYSCALL", "SetGsCrt(inter=" + std::to_string(a0) +
                                   ", mode=" + std::to_string(a1) +
                                   ", field=" + std::to_string(a2) + ")");
                return finish("SetGsCrt", 0);
            case 0x04:  // Exit(code)
                last_exit_code_ = static_cast<i32>(a0);
                exited_ = true;
                Log("SYSCALL", "Exit(code=" + std::to_string(last_exit_code_) + ")");
                if (exit_cb_) exit_cb_(last_exit_code_);
                return finish("Exit", 0, false);

            // INTC / DMAC handlers & masks
            case 0x10: {  // AddIntcHandler(cause, handler, next, arg)
                const i32 hid = next_handler_id_++;
                intc_handlers_[hid] = EeIntcHandlerEntry{hid, a0, a1, a3};
                return finish("AddIntcHandler", static_cast<u32>(hid));
            }
            case 0x11:  // RemoveIntcHandler(cause, handler_id)
                return finish("RemoveIntcHandler", intc_handlers_.erase(static_cast<i32>(a1)) ? 0u : static_cast<u32>(-1));
            case 0x12: {  // AddDmacHandler(channel, handler, next, arg)
                const i32 hid = next_handler_id_++;
                dmac_handlers_[hid] = EeIntcHandlerEntry{hid, a0, a1, a3};
                return finish("AddDmacHandler", static_cast<u32>(hid));
            }
            case 0x13:  // RemoveDmacHandler(channel, handler_id)
                return finish("RemoveDmacHandler", dmac_handlers_.erase(static_cast<i32>(a1)) ? 0u : static_cast<u32>(-1));
            case 0x14:  // EnableIntc
            case 0x1A: {  // iEnableIntc
                const bool was_enabled = (intc_mask_ & (1u << (a0 & 31u))) != 0u;
                intc_mask_ |= (1u << (a0 & 31u));
                if (intc_mask_cb_) intc_mask_cb_(1u << (a0 & 31u), true);
                return finish(id == 0x14 ? "EnableIntc" : "iEnableIntc", was_enabled ? 1u : 0u);
            }
            case 0x15:  // DisableIntc
            case 0x1B: {  // iDisableIntc
                const bool was_enabled = (intc_mask_ & (1u << (a0 & 31u))) != 0u;
                intc_mask_ &= ~(1u << (a0 & 31u));
                if (intc_mask_cb_) intc_mask_cb_(1u << (a0 & 31u), false);
                return finish(id == 0x15 ? "DisableIntc" : "iDisableIntc", was_enabled ? 1u : 0u);
            }
            case 0x16:  // EnableDmac
            case 0x1C: {  // iEnableDmac
                const bool was_enabled = (dmac_mask_ & (1u << (a0 & 31u))) != 0u;
                dmac_mask_ |= (1u << (a0 & 31u));
                return finish(id == 0x16 ? "EnableDmac" : "iEnableDmac", was_enabled ? 1u : 0u);
            }
            case 0x17:  // DisableDmac
            case 0x1D: {  // iDisableDmac
                const bool was_enabled = (dmac_mask_ & (1u << (a0 & 31u))) != 0u;
                dmac_mask_ &= ~(1u << (a0 & 31u));
                return finish(id == 0x17 ? "DisableDmac" : "iDisableDmac", was_enabled ? 1u : 0u);
            }

            // Thread management
            case 0x20: {  // CreateThread(ee_thread_t*)
                EeThreadEntry t;
                t.id = next_thread_id_++;
                if (a0 != 0u && (a0 & 0x01FFFFFFu) + 28u <= kDefaultEeRamSize) {
                    t.entry = ee.Read32(a0 + 4u);
                    t.stack = ee.Read32(a0 + 8u);
                    t.stack_size = ee.Read32(a0 + 12u);
                    t.gp = ee.Read32(a0 + 16u);
                    t.priority = static_cast<i32>(ee.Read32(a0 + 20u));
                }
                threads_[t.id] = t;
                return finish("CreateThread", t.id);
            }
            case 0x21:  // DeleteThread(tid)
                return finish("DeleteThread", threads_.erase(a0) ? 0u : static_cast<u32>(-1));
            case 0x22:  // StartThread(tid, arg)
                if (auto it = threads_.find(a0); it != threads_.end()) {
                    it->second.running = true;
                    return finish("StartThread", a0);
                }
                return finish("StartThread", static_cast<u32>(-1));
            case 0x23:  // ExitThread
            case 0x24:  // ExitDeleteThread
                return finish(id == 0x23 ? "ExitThread" : "ExitDeleteThread", 0);
            case 0x29:  // ChangeThreadPriority
            case 0x2A:  // iChangeThreadPriority
                if (auto it = threads_.find(a0); it != threads_.end()) {
                    const i32 prev = it->second.priority;
                    it->second.priority = static_cast<i32>(a1);
                    return finish("ChangeThreadPriority", static_cast<u32>(prev));
                }
                return finish("ChangeThreadPriority", 0);
            case 0x2B:  // RotateThreadReadyQueue
            case 0x2C:  // iRotateThreadReadyQueue
                return finish("RotateThreadReadyQueue", 0);
            case 0x2F:  // GetThreadId
                return finish("GetThreadId", current_thread_id_);
            case 0x30:  // ReferThreadStatus(tid, ee_thread_status_t*)
            case 0x31: {  // iReferThreadStatus
                const u32 tid = (a0 == 0u) ? current_thread_id_ : a0;
                const auto it = threads_.find(tid);
                if (it == threads_.end()) {
                    return finish("ReferThreadStatus", static_cast<u32>(-1));
                }
                const u32 status = (tid == current_thread_id_) ? 0x01u : (it->second.running ? 0x02u : 0x10u);
                if (a1 != 0u && (a1 & 0x01FFFFFFu) + 0x24u <= kDefaultEeRamSize) {
                    ee.Write32(a1 + 0x00u, status);
                    ee.Write32(a1 + 0x04u, it->second.entry);
                    ee.Write32(a1 + 0x08u, it->second.stack);
                    ee.Write32(a1 + 0x0Cu, it->second.stack_size);
                    ee.Write32(a1 + 0x10u, it->second.gp);
                    ee.Write32(a1 + 0x14u, static_cast<u32>(it->second.priority));
                    ee.Write32(a1 + 0x18u, static_cast<u32>(it->second.priority));
                    ee.Write32(a1 + 0x1Cu, it->second.attr);
                    ee.Write32(a1 + 0x20u, 0u);
                }
                return finish("ReferThreadStatus", status);
            }
            case 0x32:  // SleepThread
                return finish("SleepThread", 0);
            case 0x33:  // WakeupThread
            case 0x34:  // iWakeupThread
                return finish("WakeupThread", 0);
            case 0x35:  // CancelWakeupThread
            case 0x36:  // iCancelWakeupThread
                return finish("CancelWakeupThread", 0);
            case 0x37:  // SuspendThread
            case 0x38:  // iSuspendThread
                return finish("SuspendThread", 0);
            case 0x39:  // ResumeThread
            case 0x3A:  // iResumeThread
                return finish("ResumeThread", 0);
            case 0x3C: {  // InitMainThread(gp, stack, stack_size, args, root)
                // PS2 SDK passes stack == 0 or -1 (0xFFFFFFFF) to place the stack at top of EE RAM.
                const u32 sz = (a2 != 0u && a2 != 0xFFFFFFFFu) ? a2 : 0x00100000u;
                const u32 stack_top = (a1 != 0u && a1 != 0xFFFFFFFFu)
                                          ? ((a1 + sz) & ~0xFu)
                                          : ((kDefaultEeRamSize - 0x100u) & ~0xFu);
                const u32 stack_base = (stack_top > sz) ? (stack_top - sz) : 0u;
                EeThreadEntry main_t;
                main_t.id = 1;
                main_t.gp = a0;
                main_t.stack = stack_base;
                main_t.stack_size = sz;
                main_t.running = true;
                threads_[1] = main_t;
                current_thread_id_ = 1;
                return finish("InitMainThread", stack_top);
            }
            case 0x3D: {  // InitHeap(heap, heap_size)
                heap_base_ = (a0 != 0u) ? a0 : kDefaultHeapBase;
                const i32 sz = static_cast<i32>(a1);
                if (sz <= 0) {
                    heap_end_ = kDefaultHeapEnd;
                } else {
                    const u32 candidate = heap_base_ + static_cast<u32>(sz);
                    heap_end_ = (candidate < kDefaultEeRamSize) ? candidate : kDefaultHeapEnd;
                }
                return finish("InitHeap", heap_end_);
            }
            case 0x3E:  // EndOfHeap
                return finish("EndOfHeap", heap_end_);

            // Semaphores
            case 0x40: {  // CreateSema(ee_sema_t*)
                EeSemaEntry s;
                s.id = next_sema_id_++;
                if (a0 != 0u && (a0 & 0x01FFFFFFu) + 16u <= kDefaultEeRamSize) {
                    s.count = static_cast<i32>(ee.Read32(a0 + 0u));
                    s.max_count = static_cast<i32>(ee.Read32(a0 + 4u));
                    s.attr = ee.Read32(a0 + 12u);
                }
                semas_[s.id] = s;
                return finish("CreateSema", s.id);
            }
            case 0x41:  // DeleteSema
            case 0x49:  // iDeleteSema
                return finish("DeleteSema", semas_.erase(a0) ? 0u : static_cast<u32>(-1));
            case 0x42:  // SignalSema
            case 0x43:  // iSignalSema
                if (auto it = semas_.find(a0); it != semas_.end()) {
                    if (it->second.count < it->second.max_count) ++it->second.count;
                    return finish("SignalSema", a0);
                }
                return finish("SignalSema", static_cast<u32>(-1));
            case 0x44:  // WaitSema
                if (auto it = semas_.find(a0); it != semas_.end()) {
                    if (it->second.count > 0) --it->second.count;
                    return finish("WaitSema", a0);
                }
                return finish("WaitSema", static_cast<u32>(-1));
            case 0x45:  // PollSema
            case 0x46:  // iPollSema
                if (auto it = semas_.find(a0); it != semas_.end() && it->second.count > 0) {
                    --it->second.count;
                    return finish("PollSema", a0);
                }
                return finish("PollSema", static_cast<u32>(-1));
            case 0x47:  // ReferSemaStatus(sema_id, ee_sema_t*)
            case 0x48: {  // iReferSemaStatus
                const auto it = semas_.find(a0);
                if (it == semas_.end()) {
                    return finish("ReferSemaStatus", static_cast<u32>(-1));
                }
                if (a1 != 0u && (a1 & 0x01FFFFFFu) + 0x18u <= kDefaultEeRamSize) {
                    ee.Write32(a1 + 0x00u, static_cast<u32>(it->second.count));
                    ee.Write32(a1 + 0x04u, static_cast<u32>(it->second.max_count));
                    ee.Write32(a1 + 0x08u, 0u);  // init_count
                    ee.Write32(a1 + 0x0Cu, 0u);  // wait_threads
                    ee.Write32(a1 + 0x10u, it->second.attr);
                    ee.Write32(a1 + 0x14u, 0u);  // option
                }
                return finish("ReferSemaStatus", a0);
            }
            case 0x4A:  // SetOsdConfigParam
                return finish("SetOsdConfigParam", 0);
            case 0x4B:  // GetOsdConfigParam
                if (a0 != 0u && (a0 & 0x01FFFFFFu) + 4u <= kDefaultEeRamSize) {
                    ee.Write32(a0, 0u);
                }
                return finish("GetOsdConfigParam", 0);

            // Cache & memory
            case 0x61:  // EnableCache
            case 0x62:  // DisableCache
                return finish(id == 0x61 ? "EnableCache" : "DisableCache", 0);
            case 0x6B:  // sceSifStopDma
                return finish("SifStopDma", 0);
            case 0x64:  // FlushCache(mode)
            case 0x68:  // iFlushCache(mode)
                return finish(id == 0x64 ? "FlushCache" : "iFlushCache", 0);

            // GS IMR & VSync flag
            case 0x70:  // GsGetIMR / iGsGetIMR
                return finish("GsGetIMR", gs_imr_);
            case 0x71: {  // GsPutIMR / iGsPutIMR
                const u32 prev = gs_imr_;
                gs_imr_ = a0;
                return finish("GsPutIMR", prev);
            }
            case 0x73:  // SetVSyncFlag(flag_ptr, time_ptr)
                vsync_flag_ptr_ = a0;
                vsync_time_ptr_ = a1;
                return finish("SetVSyncFlag", 0);

            // SIF DMA & register syscalls (verified against PS2 EE ABI)
            case 0x76:  // sceSifDmaStat
                return finish("SifDmaStat", static_cast<u32>(-1));  // -1 = transfer completed
            case 0x77: {  // sceSifSetDma(SifDmaTransfer* sdd, int len)
                if (a0 != 0u && a1 > 0u && (a0 & 0x01FFFFFFu) + 16u <= kDefaultEeRamSize) {
                    u32 d_src = ee.Read32(a0 + 0u);
                    u32 d_dst = ee.Read32(a0 + 4u);
                    u32 d_sz  = ee.Read32(a0 + 8u);
                    u32 d_att = ee.Read32(a0 + 12u);
                    u32 ext_send_buf = 0u;
                    u32 ext_send_size = 0u;
                    if (a1 >= 2u && (a0 & 0x01FFFFFFu) + 32u <= kDefaultEeRamSize) {
                        const u32 s1_src = ee.Read32(a0 + 16u);
                        const u32 s1_dst = ee.Read32(a0 + 20u);
                        const u32 s1_sz  = ee.Read32(a0 + 24u);
                        const u32 s1_att = ee.Read32(a0 + 28u);
                        if (s1_src != 0u && (s1_src & 0x01FFFFFFu) + 40u <= kDefaultEeRamSize) {
                            const u32 s1_cid = ee.Read32(s1_src + 8u);
                            if ((s1_cid & 0x80000000u) != 0u) {
                                ext_send_buf = d_src;
                                ext_send_size = d_sz;
                                d_src = s1_src;
                                d_dst = s1_dst;
                                d_sz  = s1_sz;
                                d_att = s1_att;
                            }
                        }
                    }
                    std::string sum = "len=" + std::to_string(a1) +
                                      " src=0x" + ToHex(d_src) +
                                      " dst=0x" + ToHex(d_dst) +
                                      " sz=" + std::to_string(d_sz) +
                                      " attr=0x" + ToHex(d_att);
                    // The syscall dispatcher owns descriptor decoding; the platform
                    // supplies the concrete EE-RAM -> IOP-RAM memory bridge.
                    if (sif_dma_cb_ && d_sz != 0u) {
                        const bool dma_ok = sif_dma_cb_(d_src, d_dst, d_sz);
                        sum += dma_ok ? " DMA_COPY_OK" : " DMA_COPY_FAILED";
                    } else if (!sif_dma_cb_) {
                        sum += " DMA_COPY_UNBOUND";
                    }
                    if (ext_send_buf != 0u) {
                        sum += " ext_src=0x" + ToHex(ext_send_buf) +
                               " ext_sz=" + std::to_string(ext_send_size);
                    }
                    if (d_src != 0u && (d_src & 0x01FFFFFFu) + 40u <= kDefaultEeRamSize) {
                        const u32 w0  = ee.Read32(d_src + 0u);
                        const u32 w1  = ee.Read32(d_src + 4u);
                        const u32 cid = ee.Read32(d_src + 8u);   // SifCmdHeader.cid
                        const u32 opt = ee.Read32(d_src + 12u);
                        const u32 rec = ee.Read32(d_src + 16u);  // SifRpcBindPkt.rec_id
                        const u32 pkt = ee.Read32(d_src + 20u);  // SifRpcBindPkt.pkt_addr
                        const u32 rid = ee.Read32(d_src + 24u);  // SifRpcBindPkt.rpc_id
                        const u32 cli = ee.Read32(d_src + 28u);  // SifRpcBindPkt.client
                        const u32 sid = ee.Read32(d_src + 32u);  // SifRpcBindPkt.sid
                        sum += " cid=0x" + ToHex(cid) +
                               " opt=0x" + ToHex(opt) +
                               " rec=0x" + ToHex(rec) +
                               " pkt=0x" + ToHex(pkt) +
                               " rid=0x" + ToHex(rid) +
                               " cli=0x" + ToHex(cli) +
                               " sid=0x" + ToHex(sid) +
                               " hdr=[0x" + ToHex(w0) + ",0x" + ToHex(w1) + "]";

                        // Route documented PS2 SIF RPC commands via modular IopRpcHle
                        if (cid == kSifCmdBindRpc) {
                            const auto br = iop_rpc_.HandleBind(ee, cli, sid);
                            if (br.handled) {
                                if (auto it = semas_.find(static_cast<i32>(br.sema_to_signal)); it != semas_.end()) {
                                    if (it->second.count < it->second.max_count) {
                                        ++it->second.count;
                                    }
                                }
                                sum += br.summary;
                                Log("SIF", iop_rpc_.LastSummary());
                            }
                        } else if (cid == kSifCmdCallRpc) {
                            const auto cr = iop_rpc_.HandleCall(ee, d_src, ext_send_buf, ext_send_size);
                            if (cr.handled) {
                                if (auto it = semas_.find(static_cast<i32>(cr.sema_to_signal)); it != semas_.end()) {
                                    if (it->second.count < it->second.max_count) {
                                        ++it->second.count;
                                    }
                                }
                            }
                            if (!cr.summary.empty()) {
                                sum += cr.summary;
                                Log("SIF", iop_rpc_.LastSummary());
                            }
                        } else if (cid == kSifCmdResetIop) {
                            // Handle documented PS2 SIF_CMD_RESET_IOP (0x80000003)
                            sif_regs_[0x4u] = 0x00070000u;  // SIFINIT | CMDINIT | BOOTEND
                            sum += " -> RESET_IOP_OK";
                            Log("SIF", "SIF_CMD_RESET_IOP completed (SMFLG=0x00070000)");
                        } else if (cid == 0x80000002u) {
                            // Documented PS2 SIF_CMD_INIT_CMD (0x80000002): queue SIF0 (ch=5) SET_SREG reply
                            const u32 mainaddr = SifReg(0x80000000u);
                            if (opt == 1u) {
                                pending_sif0_init_reply_ = true;
                            }
                            sum += " -> INIT_CMD(opt=0x" + ToHex(opt) + ", main=0x" + ToHex(mainaddr) + ")";
                            Log("SIF", "SIF_CMD_INIT_CMD opt=0x" + ToHex(opt) + " main=0x" + ToHex(mainaddr) +
                                           " src=0x" + ToHex(d_src));
                        }
                    }
                    last_sif_dma_summary_ = std::move(sum);
                }
                return finish("SifSetDma", 1u);
            }
            case 0x78:  // sceSifSetDChain
                return finish("SifSetDChain", 0);
            case 0x79:  // sceSifSetReg(reg, val)
                if (a0 == 0x4u) {
                    // Single-threaded HLE: IOP reboot/sync completes instantly
                    sif_regs_[0x4u] = a1 | 0x00070000u;
                } else {
                    sif_regs_[a0] = a1;
                }
                return finish("SifSetReg", 0);
            case 0x7A: {  // sceSifGetReg(reg)
                last_sif_get_reg_ = a0;
                const auto it = sif_regs_.find(a0);
                return finish("SifGetReg", (it != sif_regs_.end()) ? it->second : 0u);
            }

            case 0x7C:  // Deci2Call (debug monitor stub: -1 when no DECI2 host debugger attached)
                return finish("Deci2Call", static_cast<u32>(-1));
            case 0x7D:  // PSMode
                return finish("PSMode", 0);
            case 0x7E:  // MachineType
                return finish("MachineType", 0);
            case 0x7F:  // GetMemorySize
                return finish("GetMemorySize", kDefaultEeRamSize);
            case 0x82:  // InitTLB
                return finish("InitTLB", 0);
            case 0x85:  // SetMemoryMode
                memory_mode_ = a0;
                return finish("SetMemoryMode", 0);

            default: {
                ++unhandled_count_;
                last_syscall_name_ = "UNIMPLEMENTED";
                last_unhandled_summary_ = "id=0x" + ToHex(raw_syscall_id) + " at PC=0x" + ToHex(pc);
                Log("SYSCALL", "Unhandled EE SYSCALL id=0x" + ToHex(raw_syscall_id) +
                                   " at PC=0x" + ToHex(pc) +
                                   " a0=0x" + ToHex(a0) + " a1=0x" + ToHex(a1));
                return SyscallResult{false, "UNIMPLEMENTED"};
            }
        }
    }

    [[nodiscard]] u64 HandledCount() const noexcept { return handled_count_; }
    [[nodiscard]] u64 UnhandledCount() const noexcept { return unhandled_count_; }
    [[nodiscard]] u32 LastSyscallId() const noexcept { return last_syscall_id_; }
    [[nodiscard]] u32 LastSifGetReg() const noexcept { return last_sif_get_reg_; }
    [[nodiscard]] const std::string& LastSifDmaSummary() const noexcept { return last_sif_dma_summary_; }
    [[nodiscard]] const std::string& LastUnhandledSummary() const noexcept { return last_unhandled_summary_; }
    [[nodiscard]] const char* LastSyscallName() const noexcept { return last_syscall_name_; }
    [[nodiscard]] u32 HeapBase() const noexcept { return heap_base_; }
    [[nodiscard]] u32 HeapEnd() const noexcept { return heap_end_; }
    [[nodiscard]] u32 GsImr() const noexcept { return gs_imr_; }
    [[nodiscard]] u32 IntcMask() const noexcept { return intc_mask_; }
    [[nodiscard]] u32 DmacMask() const noexcept { return dmac_mask_; }
    [[nodiscard]] u32 SifReg(u32 reg) const noexcept {
        const auto it = sif_regs_.find(reg);
        return (it != sif_regs_.end()) ? it->second : 0u;
    }
    [[nodiscard]] bool HasExited() const noexcept { return exited_; }
    [[nodiscard]] i32 LastExitCode() const noexcept { return last_exit_code_; }
    [[nodiscard]] std::size_t ThreadCount() const noexcept { return threads_.size(); }
    [[nodiscard]] std::size_t SemaCount() const noexcept { return semas_.size(); }
    [[nodiscard]] const std::unordered_map<i32, EeIntcHandlerEntry>& DmacHandlers() const noexcept { return dmac_handlers_; }
    [[nodiscard]] const IopRpcHle& IopRpc() const noexcept { return iop_rpc_; }
    [[nodiscard]] IopRpcHle& IopRpcMutable() noexcept { return iop_rpc_; }
    [[nodiscard]] bool ConsumePendingSif0InitReply() noexcept {
        const bool p = pending_sif0_init_reply_;
        pending_sif0_init_reply_ = false;
        return p;
    }

private:
    void Log(const std::string& cat, const std::string& msg) {
        if (log_cb_) log_cb_(cat, msg);
    }

    static std::string ToHex(u32 v) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string s(8, '0');
        for (int i = 7; i >= 0; --i) {
            s[static_cast<std::size_t>(i)] = kHex[v & 0xFu];
            v >>= 4;
        }
        return s;
    }

    LogCallback log_cb_;
    IntcMaskCallback intc_mask_cb_;
    ExitCallback exit_cb_;
    SifDmaCallback sif_dma_cb_;

    std::unordered_map<u32, EeThreadEntry> threads_;
    std::unordered_map<u32, EeSemaEntry> semas_;
    std::unordered_map<i32, EeIntcHandlerEntry> intc_handlers_;
    std::unordered_map<i32, EeIntcHandlerEntry> dmac_handlers_;
    std::unordered_map<u32, u32> sif_regs_;

    u32 next_thread_id_ = 2;
    u32 next_sema_id_ = 1;
    i32 next_handler_id_ = 1;
    u32 current_thread_id_ = 1;
    u32 heap_base_ = kDefaultHeapBase;
    u32 heap_end_ = kDefaultHeapEnd;
    u32 intc_mask_ = 0;
    u32 dmac_mask_ = 0;
    u32 gs_imr_ = 0x0000FF00u;
    u32 vsync_flag_ptr_ = 0;
    u32 vsync_time_ptr_ = 0;
    u32 memory_mode_ = 0;
    i32 last_exit_code_ = 0;
    bool exited_ = false;
    u64 handled_count_ = 0;
    u64 unhandled_count_ = 0;
    u32 last_syscall_id_ = 0;
    u32 last_sif_get_reg_ = 0;
    std::string last_sif_dma_summary_;
    std::string last_unhandled_summary_;
    bool pending_sif0_init_reply_ = false;
    IopRpcHle iop_rpc_;
    const char* last_syscall_name_ = "none";
};

}  // namespace ps2sdk::homelab
