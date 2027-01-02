#include "ps2sdk/iop/ee_iop_host_adapter.hpp"
#include "ps2x/iop/ps2_path.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <system_error>
#if !defined(_WIN32)
#include <sys/types.h>
#endif

namespace ps2sdk::iop {
namespace {
#if defined(_WIN32)
bool SeekFile(std::FILE* file, uint64_t offset) {
    return offset <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) &&
           ::_fseeki64(file, static_cast<int64_t>(offset), SEEK_SET) == 0;
}
bool SeekEnd(std::FILE* file) { return ::_fseeki64(file, 0, SEEK_END) == 0; }
int64_t TellFile(std::FILE* file) { return ::_ftelli64(file); }
#else
bool SeekFile(std::FILE* file, uint64_t offset) {
    return offset <= static_cast<uint64_t>(std::numeric_limits<off_t>::max()) &&
           ::fseeko(file, static_cast<off_t>(offset), SEEK_SET) == 0;
}
bool SeekEnd(std::FILE* file) { return ::fseeko(file, 0, SEEK_END) == 0; }
int64_t TellFile(std::FILE* file) { return static_cast<int64_t>(::ftello(file)); }
#endif
} // namespace


EeIopHostAdapter::EeIopHostAdapter(ee::EeRuntime& ee, std::filesystem::path disc_root)
    : ee_(ee), disc_root_(std::move(disc_root)) {
    if (disc_root_.empty()) disc_root_ = std::filesystem::current_path();
    std::error_code ec;
    disc_root_ = std::filesystem::weakly_canonical(disc_root_, ec);
    if (ec) disc_root_ = std::filesystem::absolute(disc_root_).lexically_normal();
}

void EeIopHostAdapter::SetDiscRoot(std::filesystem::path root) {
    std::error_code ec;
    auto normalized = std::filesystem::weakly_canonical(root, ec);
    if (ec) normalized = std::filesystem::absolute(root).lexically_normal();
    std::lock_guard<std::mutex> lock(mutex_);
    disc_root_ = std::move(normalized);
}

void EeIopHostAdapter::SetDiscImage(std::filesystem::path image) {
    std::filesystem::path normalized;
    if (!image.empty()) {
        std::error_code ec;
        normalized = std::filesystem::weakly_canonical(image, ec);
        if (ec) normalized = std::filesystem::absolute(image).lexically_normal();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    disc_image_ = std::move(normalized);
}

void EeIopHostAdapter::SetDiscFileReader(DiscFileReader reader) {
    std::lock_guard<std::mutex> lock(mutex_);
    disc_file_reader_ = std::move(reader);
}

void EeIopHostAdapter::HandleSifTransfer(const ps2x::iop::SifTransfer& transfer) {
    if (subsystem_) subsystem_->onSifTransfer(transfer);
}

bool EeIopHostAdapter::TransferSifDma(const ps2x::iop::SifTransfer& transfer) {
    if (!subsystem_ || transfer.size == 0u) return false;

    // Services observe the transfer intent before data becomes visible.
    auto notification = transfer;
    notification.phase = ps2x::iop::SifTransferPhase::BeforeCopy;
    subsystem_->onSifTransfer(notification);

    bool copied = false;
    if (transfer.kind == ps2x::iop::SifTransferKind::SetDma) {
        // SIF0 channel 5: EE main RAM -> IOP RAM.
        std::vector<u8> payload(transfer.size);
        copied = readGuest(transfer.sourceAddress, payload.data(), payload.size()) &&
                 writeIopMemory(transfer.destinationAddress, payload.data(), payload.size());
    } else if (transfer.kind == ps2x::iop::SifTransferKind::GetOtherData) {
        // SIF1 channel 6 / GetOtherData: IOP RAM -> EE main RAM.
        std::vector<u8> payload(transfer.size);
        copied = readIopMemory(transfer.sourceAddress, payload.data(), payload.size()) &&
                 writeGuest(transfer.destinationAddress, payload.data(), payload.size());
    }

    if (!copied) return false;
    notification.phase = ps2x::iop::SifTransferPhase::AfterCopy;
    subsystem_->onSifTransfer(notification);
    return true;
}

EeIopHostAdapter::~EeIopHostAdapter() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [handle, file] : files_) {
        (void)handle;
        if (file.stream) std::fclose(file.stream);
    }
}

bool EeIopHostAdapter::validGuestRange(uint32_t address, size_t size,
                                       uint32_t& normalized) const noexcept {
    const uint64_t physical = static_cast<uint64_t>(address & 0x1FFFFFFFu);
    if (physical >= ee_.MainRamSize() || size > ee_.MainRamSize() - physical ||
        physical > std::numeric_limits<uint32_t>::max()) return false;
    normalized = static_cast<uint32_t>(physical);
    return true;
}

bool EeIopHostAdapter::normalizeGuestAddress(uint32_t address, uint32_t& normalized) const {
    return validGuestRange(address, 0, normalized);
}

bool EeIopHostAdapter::readGuest(uint32_t address, void* destination, size_t size) const {
    if (!destination && size) return false;
    uint32_t physical = 0;
    if (!validGuestRange(address, size, physical)) return false;
    if (!size) return true;
    std::vector<u8> bytes(size);
    for (size_t i = 0; i < size; ++i) bytes[i] = ee_.Read8(physical + static_cast<uint32_t>(i));
    std::memcpy(destination, bytes.data(), size);
    return true;
}

bool EeIopHostAdapter::writeGuest(uint32_t address, const void* source, size_t size) {
    if (!source && size) return false;
    uint32_t physical = 0;
    if (!validGuestRange(address, size, physical)) return false;
    return size == 0 || ee_.LoadBuffer(physical, static_cast<const u8*>(source), size);
}

bool EeIopHostAdapter::zeroGuest(uint32_t address, size_t size) {
    uint32_t physical = 0;
    return validGuestRange(address, size, physical) && ee_.ClearBuffer(physical, size);
}

bool EeIopHostAdapter::readIopMemory(uint32_t address, void* destination, size_t size) const {
    return subsystem_ && (destination || size == 0) &&
           subsystem_->readMemory(address, destination, size);
}

bool EeIopHostAdapter::writeIopMemory(uint32_t address, const void* source, size_t size) {
    return subsystem_ && (source || size == 0) &&
           subsystem_->writeMemory(address, source, size);
}

bool EeIopHostAdapter::zeroIopMemory(uint32_t address, size_t size) {
    return subsystem_ && subsystem_->zeroMemory(address, size);
}

bool EeIopHostAdapter::normalizeIopAddress(uint32_t address, uint32_t& normalized) const {
    if (!subsystem_ || !subsystem_->isMemoryRange(address, 0)) {
        normalized = 0;
        return false;
    }
    normalized = address;
    return true;
}

uint32_t EeIopHostAdapter::allocateIopHandle(ps2x::iop::IopHandleKind kind) {
    (void)kind;
    return allocateGuest(64u, 16u);
}

uint32_t EeIopHostAdapter::allocateGuest(uint32_t size, uint32_t alignment) {
    if (alignment == 0 || (alignment & (alignment - 1u)) != 0u) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t aligned = (static_cast<uint64_t>(next_guest_allocation_) + alignment - 1u) &
                             ~static_cast<uint64_t>(alignment - 1u);
    if (aligned > kGuestAllocationLimit || size > kGuestAllocationLimit - aligned) return 0;
    const uint32_t address = static_cast<uint32_t>(aligned);
    next_guest_allocation_ = address + size;
    allocations_.emplace(address, size);
    if (!ee_.ClearBuffer(address, size)) {
        allocations_.erase(address);
        return 0;
    }
    return address;
}

void EeIopHostAdapter::freeGuest(uint32_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = allocations_.find(address);
    if (it == allocations_.end()) return;
    (void)ee_.ClearBuffer(address, it->second);
    allocations_.erase(it); // bump space is deliberately not reused during a live session
}

void EeIopHostAdapter::audioCommand(uint32_t sid, uint32_t function,
                                    ps2x::iop::GuestBuffer send,
                                    ps2x::iop::GuestBuffer receive) {
    (void)sid; (void)function; (void)send; (void)receive;
}

void EeIopHostAdapter::audioOutput(const int16_t* samples, size_t frames) {
    (void)samples; (void)frames;
}

std::string EeIopHostAdapter::hostPath(ps2x::iop::HostPathKind kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    switch (kind) {
        case ps2x::iop::HostPathKind::CdImage:
            return disc_image_.string();
        case ps2x::iop::HostPathKind::CdRoot:
        case ps2x::iop::HostPathKind::ElfDirectory:
        case ps2x::iop::HostPathKind::HostRoot:
            return disc_root_.string();
        case ps2x::iop::HostPathKind::MemoryCardRoot:
            return {};
    }
    return {};
}

std::string EeIopHostAdapter::translateGuestPath(std::string_view path) const {
    if (path.empty()) return {};
    std::lock_guard<std::mutex> lock(mutex_);
    const auto parsed = ps2x::iop::parsePs2Path(path);
    if (!parsed || (parsed.device != ps2x::iop::Ps2PathDevice::Cdrom &&
                    parsed.device != ps2x::iop::Ps2PathDevice::Host)) return {};
    std::string cleaned = parsed.path;
    std::replace(cleaned.begin(), cleaned.end(), '\\', '/');
    while (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(cleaned.begin());
    const auto relative = std::filesystem::path(cleaned).lexically_normal();
    if (relative.empty() || relative.is_absolute()) return {};
    for (const auto& part : relative) if (part == "..") return {};
    if (parsed.device == ps2x::iop::Ps2PathDevice::Cdrom && disc_file_reader_) {
        return std::string("ps2disc://") + relative.generic_string();
    }
    const auto candidate = (disc_root_ / relative).lexically_normal();
    const auto root_text = disc_root_.generic_string();
    const auto candidate_text = candidate.generic_string();
    if (candidate_text != root_text &&
        (candidate_text.size() <= root_text.size() ||
         candidate_text.compare(0, root_text.size(), root_text) != 0 ||
         candidate_text[root_text.size()] != '/')) return {};
    return candidate.string();
}

uint64_t EeIopHostAdapter::openHostFile(std::string_view path) {
    if (path.empty()) return 0;
    if (path.rfind("ps2disc://", 0u) == 0u) {
        DiscFileReader reader;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            reader = disc_file_reader_;
        }
        if (!reader) return 0;
        const std::string guest_path(path.substr(10u));
        if (guest_path.empty()) return 0;
        std::vector<uint8_t> probe;
        uint64_t size = 0;
        if (!reader(guest_path, 0u, 0u, probe, size) || !probe.empty()) return 0;
        std::lock_guard<std::mutex> lock(mutex_);
        uint64_t handle = next_file_handle_++;
        if (!handle) handle = next_file_handle_++;
        HostFile file{};
        file.size = size;
        file.disc_path = guest_path;
        file.is_disc_file = true;
        files_.emplace(handle, std::move(file));
        return handle;
    }
    std::FILE* stream = std::fopen(std::string(path).c_str(), "rb");
    if (!stream) return 0;
    if (!SeekEnd(stream)) { std::fclose(stream); return 0; }
    const auto end = TellFile(stream);
    if (end < 0 || !SeekFile(stream, 0)) { std::fclose(stream); return 0; }
    std::lock_guard<std::mutex> lock(mutex_);
    uint64_t handle = next_file_handle_++;
    if (!handle) handle = next_file_handle_++;
    files_.emplace(handle, HostFile{stream, static_cast<uint64_t>(end), {}, {}, false});
    return handle;
}

bool EeIopHostAdapter::hostFileSize(uint64_t handle, uint64_t& size) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = files_.find(handle);
    if (it == files_.end()) return false;
    size = it->second.size;
    return true;
}

bool EeIopHostAdapter::readHostFile(uint64_t handle, uint64_t offset, void* destination,
                                    size_t size, size_t& bytesRead) {
    bytesRead = 0;
    if (!destination && size) return false;
    DiscFileReader reader;
    std::string disc_path;
    uint64_t expected_disc_size = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = files_.find(handle);
        if (it == files_.end() || offset > it->second.size) return false;
        if (it->second.is_disc_file) {
            reader = disc_file_reader_;
            disc_path = it->second.disc_path;
            expected_disc_size = it->second.size;
        } else if (!it->second.bytes.empty() || it->second.stream == nullptr) {
            const auto available = static_cast<uint64_t>(it->second.bytes.size()) - offset;
            bytesRead = static_cast<size_t>(std::min<uint64_t>(available, size));
            if (bytesRead != 0u)
                std::memcpy(destination, it->second.bytes.data() + static_cast<size_t>(offset), bytesRead);
            return true;
        } else {
            if (!SeekFile(it->second.stream, offset)) return false;
            bytesRead = size ? std::fread(destination, 1, size, it->second.stream) : 0;
            if (bytesRead < size && std::ferror(it->second.stream)) {
                std::clearerr(it->second.stream);
                return false;
            }
            return true;
        }
    }
    if (!reader) return false;
    std::vector<uint8_t> range;
    uint64_t total_size = 0;
    if (!reader(disc_path, offset, size, range, total_size) || total_size != expected_disc_size ||
        range.size() > size || offset > total_size || range.size() > total_size - offset) return false;
    if (size != 0u && !range.empty()) std::memcpy(destination, range.data(), range.size());
    bytesRead = range.size();
    return true;
}

void EeIopHostAdapter::closeHostFile(uint64_t handle) {
    std::FILE* stream = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = files_.find(handle);
        if (it == files_.end()) return;
        stream = it->second.stream;
        files_.erase(it);
    }
    if (stream) std::fclose(stream);
}

int32_t EeIopHostAdapter::memoryCard(const ps2x::iop::MemoryCardRequest& request) {
    (void)request;
    return -1; // no memory-card backend is connected yet
}

bool EeIopHostAdapter::hasGuestFunction(uint32_t address) const {
    return ee_.HasFunction(address);
}

bool EeIopHostAdapter::invokeGuestFunction(uint64_t callToken, uint32_t address,
                                           uint32_t a0, uint32_t a1, uint32_t a2,
                                           uint32_t a3, uint32_t* resultAddress) {
    (void)callToken;
    if (!ee_.HasFunction(address)) return false;
    ee_.SetGprU32(4, a0); ee_.SetGprU32(5, a1);
    ee_.SetGprU32(6, a2); ee_.SetGprU32(7, a3);
    ee_.DispatchCall(address);
    if (resultAddress) *resultAddress = ee_.GetGprU32(2);
    return true;
}

bool EeIopHostAdapter::sendSifCommand(uint32_t commandId, const void* packet,
                                      size_t packetSize) {
    // Bounded IOP->EE transport queue. Delivery into EE SIF0/INTC is deliberately
    // a separate step; accepting a packet here must not imply guest completion.
    if ((packetSize != 0u && packet == nullptr) ||
        packetSize > kMaxSifCommandPacketSize) {
        std::lock_guard<std::mutex> lock(mutex_);
        ++dropped_sif_commands_;
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_sif_commands_.size() >= kMaxPendingSifCommands) {
        ++dropped_sif_commands_;
        return false;
    }
    SifCommandMessage message;
    message.command_id = commandId;
    const auto* bytes = static_cast<const uint8_t*>(packet);
    if (packetSize != 0u) message.packet.assign(bytes, bytes + packetSize);
    pending_sif_commands_.push_back(std::move(message));
    return true;
}

bool EeIopHostAdapter::TryPeekSifCommand(SifCommandMessage& message) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_sif_commands_.empty()) return false;
    message = pending_sif_commands_.front();
    return true;
}

bool EeIopHostAdapter::TryPopSifCommand(SifCommandMessage& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_sif_commands_.empty()) return false;
    message = std::move(pending_sif_commands_.front());
    pending_sif_commands_.pop_front();
    return true;
}

void EeIopHostAdapter::ResetSifCommands() {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_sif_commands_.clear();
    dropped_sif_commands_ = 0;
}

std::size_t EeIopHostAdapter::PendingSifCommandCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pending_sif_commands_.size();
}

uint64_t EeIopHostAdapter::DroppedSifCommandCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dropped_sif_commands_;
}

void EeIopHostAdapter::log(ps2x::iop::LogLevel level, std::string_view message) {
    const char* prefix = "INFO";
    switch (level) {
        case ps2x::iop::LogLevel::Debug: prefix = "DEBUG"; break;
        case ps2x::iop::LogLevel::Info: prefix = "INFO"; break;
        case ps2x::iop::LogLevel::Warning: prefix = "WARN"; break;
        case ps2x::iop::LogLevel::Error: prefix = "ERROR"; break;
    }
    std::clog << "[ps2xIOP/" << prefix << "] " << message << '\n';
}

} // namespace ps2sdk::iop
