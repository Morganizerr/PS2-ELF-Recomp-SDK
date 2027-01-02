#pragma once

#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2x/iop/iop_host.h"
#include "ps2x/iop/iop_subsystem.h"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstdio>

namespace ps2sdk::iop {

// Concrete bridge from the SDK EE memory/dispatch model to upstream ps2xIOP.
// It intentionally does not depend on upstream PS2Runtime (which also brings
// the upstream renderer, VFS, audio backend and platform runner).
class EeIopHostAdapter final : public ps2x::iop::IopHost {
public:
    struct SifCommandMessage {
        uint32_t command_id = 0;
        std::vector<uint8_t> packet;
    };
    static constexpr std::size_t kMaxPendingSifCommands = 64u;
    static constexpr std::size_t kMaxSifCommandPacketSize = 4096u;
    explicit EeIopHostAdapter(ee::EeRuntime& ee, std::filesystem::path disc_root = {});
    ~EeIopHostAdapter() override;

    void AttachSubsystem(ps2x::iop::IopSubsystem& subsystem) noexcept { subsystem_ = &subsystem; }
    void SetDiscRoot(std::filesystem::path root);
    void SetDiscImage(std::filesystem::path image);
    using DiscFileReader = std::function<bool(std::string_view, uint64_t, size_t,
                                               std::vector<uint8_t>&, uint64_t&)>;
    void SetDiscFileReader(DiscFileReader reader);
    void HandleSifTransfer(const ps2x::iop::SifTransfer& transfer);
    // Execute a complete, validated EE<->IOP SIF DMA and notify IOP services
    // before and after the memory movement. SetDma is EE->IOP; GetOtherData is IOP->EE.
    [[nodiscard]] bool TransferSifDma(const ps2x::iop::SifTransfer& transfer);

    bool readGuest(uint32_t address, void* destination, size_t size) const override;
    bool writeGuest(uint32_t address, const void* source, size_t size) override;
    bool zeroGuest(uint32_t address, size_t size) override;
    bool normalizeGuestAddress(uint32_t address, uint32_t& normalized) const override;
    bool readIopMemory(uint32_t address, void* destination, size_t size) const override;
    bool writeIopMemory(uint32_t address, const void* source, size_t size) override;
    bool zeroIopMemory(uint32_t address, size_t size) override;
    bool normalizeIopAddress(uint32_t address, uint32_t& normalized) const override;
    uint32_t allocateIopHandle(ps2x::iop::IopHandleKind kind) override;
    uint32_t allocateGuest(uint32_t size, uint32_t alignment) override;
    void freeGuest(uint32_t address) override;
    void audioCommand(uint32_t sid, uint32_t function, ps2x::iop::GuestBuffer send,
                      ps2x::iop::GuestBuffer receive) override;
    void audioOutput(const int16_t* samples, size_t frames) override;
    std::string hostPath(ps2x::iop::HostPathKind kind) const override;
    std::string translateGuestPath(std::string_view path) const override;
    uint64_t openHostFile(std::string_view path) override;
    bool hostFileSize(uint64_t handle, uint64_t& size) const override;
    bool readHostFile(uint64_t handle, uint64_t offset, void* destination,
                      size_t size, size_t& bytesRead) override;
    void closeHostFile(uint64_t handle) override;
    int32_t memoryCard(const ps2x::iop::MemoryCardRequest& request) override;
    bool hasGuestFunction(uint32_t address) const override;
    bool invokeGuestFunction(uint64_t callToken, uint32_t address, uint32_t a0,
                             uint32_t a1, uint32_t a2, uint32_t a3,
                             uint32_t* resultAddress) override;
    bool sendSifCommand(uint32_t commandId, const void* packet, size_t packetSize) override;
    [[nodiscard]] bool TryPeekSifCommand(SifCommandMessage& message) const;
    [[nodiscard]] bool TryPopSifCommand(SifCommandMessage& message);
    void ResetSifCommands();
    [[nodiscard]] std::size_t PendingSifCommandCount() const;
    [[nodiscard]] uint64_t DroppedSifCommandCount() const;
    void log(ps2x::iop::LogLevel level, std::string_view message) override;

private:
    struct HostFile {
        std::FILE* stream = nullptr;
        uint64_t size = 0;
        std::vector<uint8_t> bytes;
        std::string disc_path;
        bool is_disc_file = false;
    };
    bool validGuestRange(uint32_t address, size_t size, uint32_t& normalized) const noexcept;

    ee::EeRuntime& ee_;
    ps2x::iop::IopSubsystem* subsystem_ = nullptr;
    std::filesystem::path disc_root_;
    std::filesystem::path disc_image_;
    DiscFileReader disc_file_reader_;
    mutable std::mutex mutex_;
    std::unordered_map<uint64_t, HostFile> files_;
    std::deque<SifCommandMessage> pending_sif_commands_;
    uint64_t dropped_sif_commands_ = 0;
    std::unordered_map<uint32_t, uint32_t> allocations_;
    uint64_t next_file_handle_ = 1;
    uint32_t next_guest_allocation_ = 0x01E00000u;
    static constexpr uint32_t kGuestAllocationLimit = 0x02000000u;
};

} // namespace ps2sdk::iop
