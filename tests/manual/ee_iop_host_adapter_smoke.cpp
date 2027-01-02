#include "ps2sdk/iop/ee_iop_host_adapter.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::iop::EeIopHostAdapter host(ee);
    ps2x::iop::IopSubsystem iop(host);
    host.AttachSubsystem(iop);
    const auto temp_root = std::filesystem::temp_directory_path() / "ps2sdk-disc-root-smoke";
    const auto temp_image = std::filesystem::temp_directory_path() / "ps2sdk-disc-image-smoke.iso";
    std::error_code path_error;
    std::filesystem::create_directories(temp_root, path_error);
    if (path_error) return 19;
    {
        std::ofstream image_file(temp_image, std::ios::binary | std::ios::trunc);
        const std::array<uint8_t, 4> image_bytes{0x50, 0x53, 0x32, 0x21};
        image_file.write(reinterpret_cast<const char*>(image_bytes.data()),
                          static_cast<std::streamsize>(image_bytes.size()));
        if (!image_file) return 20;
    }
    host.SetDiscRoot(temp_root);
    host.SetDiscImage(temp_image);
    const auto cd_root = host.hostPath(ps2x::iop::HostPathKind::CdRoot);
    const auto cd_image = host.hostPath(ps2x::iop::HostPathKind::CdImage);
    if (cd_root != std::filesystem::weakly_canonical(temp_root).string() ||
        cd_image != std::filesystem::weakly_canonical(temp_image).string() ||
        cd_root == cd_image) {
        std::cerr << "CDVD image path and virtual-disc root were not kept separate\n";
        return 21;
    }
    const auto image_handle = host.openHostFile(cd_image);
    uint64_t image_size = 0;
    std::array<uint8_t, 4> image_read{};
    size_t image_bytes_read = 0;
    if (!image_handle || !host.hostFileSize(image_handle, image_size) || image_size != 4u ||
        !host.readHostFile(image_handle, 0u, image_read.data(), image_read.size(), image_bytes_read) ||
        image_bytes_read != image_read.size() || image_read != std::array<uint8_t, 4>{0x50, 0x53, 0x32, 0x21}) {
        std::cerr << "CDVD image path could not open/read the actual image file\n";
        return 22;
    }
    host.closeHostFile(image_handle);

    // IOP cdrom0: paths must resolve through the mounted disc reader, not the
    // host directory. The callback simulates DiscSession's ISO9660 file lookup.
    const std::vector<uint8_t> disc_file = {
        'B', 'O', 'O', 'T', '=', 'c', 'd', 'r', 'o', 'm', '0', ':', '\\', 'H', 'M', '.', 'E', 'L', 'F'
    };
    host.SetDiscFileReader([&](std::string_view path, uint64_t offset, size_t length,
                               std::vector<uint8_t>& bytes, uint64_t& total_size) {
        if (path != "SYSTEM.CNF") return false;
        total_size = disc_file.size();
        if (offset > total_size) return false;
        const size_t count = static_cast<size_t>(std::min<uint64_t>(length, total_size - offset));
        bytes.assign(disc_file.begin() + static_cast<std::ptrdiff_t>(offset),
                     disc_file.begin() + static_cast<std::ptrdiff_t>(offset + count));
        return true;
    });
    const auto virtual_path = host.translateGuestPath("CdRoM0:\\SYSTEM.CNF;1");
    const auto virtual_handle = host.openHostFile(virtual_path);
    uint64_t virtual_size = 0;
    std::array<uint8_t, 4> virtual_read{};
    size_t virtual_bytes_read = 0;
    if (virtual_path != "ps2disc://SYSTEM.CNF" || !virtual_handle ||
        !host.hostFileSize(virtual_handle, virtual_size) || virtual_size != 19u ||
        !host.readHostFile(virtual_handle, 5u, virtual_read.data(), virtual_read.size(), virtual_bytes_read) ||
        virtual_bytes_read != virtual_read.size() ||
        virtual_read != std::array<uint8_t, 4>{'c', 'd', 'r', 'o'}) {
        std::cerr << "IOP cdrom0 path did not resolve through the virtual disc reader\n";
        return 23;
    }
    std::array<uint8_t, 4> second_range{};
    size_t second_bytes_read = 0;
    if (!host.readHostFile(virtual_handle, 13u, second_range.data(), second_range.size(), second_bytes_read) ||
        second_bytes_read != 4u || second_range != std::array<uint8_t, 4>{'H', 'M', '.', 'E'}) {
        std::cerr << "IOP virtual-disc handle did not perform an independent ranged read\n";
        return 24;
    }
    size_t eof_bytes_read = 99u;
    if (!host.readHostFile(virtual_handle, virtual_size, second_range.data(), second_range.size(), eof_bytes_read) ||
        eof_bytes_read != 0u) {
        std::cerr << "IOP virtual-disc EOF read was not bounded\n";
        return 25;
    }
    host.closeHostFile(virtual_handle);

    std::filesystem::remove(temp_image, path_error);
    std::filesystem::remove(temp_root, path_error);

    const std::array<uint8_t, 4> input{0x12, 0x34, 0x56, 0x78};
    std::array<uint8_t, 4> output{};
    if (!host.writeGuest(0x00100000u, input.data(), input.size()) ||
        !host.readGuest(0x80100000u, output.data(), output.size()) ||
        output != input) {
        std::cerr << "EE guest memory bridge failed\n";
        return 1;
    }

    const uint32_t iop_addr = iop.allocateMemory(16u, 16u);
    if (!iop_addr) {
        std::cerr << "IOP allocator failed\n";
        return 2;
    }
    if (!host.writeIopMemory(iop_addr, input.data(), input.size()) ||
        !host.readIopMemory(iop_addr, output.data(), output.size()) ||
        output != input) {
        std::cerr << "IOP memory bridge failed\n";
        return 3;
    }

    // Exercise both directions of the SIF DMA bridge with distinct EE/IOP addresses.
    const std::array<uint8_t, 4> ee_to_iop{0xA1, 0xB2, 0xC3, 0xD4};
    if (!host.writeGuest(0x00110000u, ee_to_iop.data(), ee_to_iop.size())) return 6;
    const auto iop_dma_addr = iop.allocateMemory(16u, 16u);
    if (!iop_dma_addr || !host.TransferSifDma({
            ps2x::iop::SifTransferKind::SetDma,
            ps2x::iop::SifTransferPhase::AfterCopy,
            0x00110000u, iop_dma_addr, 4u})) {
        std::cerr << "EE-to-IOP SIF DMA failed\n";
        return 7;
    }
    output.fill(0);
    if (!host.readIopMemory(iop_dma_addr, output.data(), output.size()) || output != ee_to_iop) return 8;

    const std::array<uint8_t, 4> iop_to_ee{0xDE, 0xAD, 0xBE, 0xEF};
    if (!host.writeIopMemory(iop_dma_addr, iop_to_ee.data(), iop_to_ee.size()) ||
        !host.TransferSifDma({
            ps2x::iop::SifTransferKind::GetOtherData,
            ps2x::iop::SifTransferPhase::AfterCopy,
            iop_dma_addr, 0x00120000u, 4u})) {
        std::cerr << "IOP-to-EE SIF DMA failed\n";
        return 9;
    }
    output.fill(0);
    if (!host.readGuest(0x00120000u, output.data(), output.size()) || output != iop_to_ee) return 10;

    const uint32_t guest_alloc = host.allocateGuest(32u, 16u);
    if (!guest_alloc || !host.zeroGuest(guest_alloc, 32u)) {
        std::cerr << "EE guest allocator failed\n";
        return 4;
    }

    // IOP-originated SIF command packets are accepted into a bounded transport
    // queue, preserved byte-for-byte, and can be drained by the EE-side pump.
    const std::array<uint8_t, 5> sif_packet{0x10, 0x20, 0x30, 0x40, 0x50};
    if (!host.sendSifCommand(0x80000001u, sif_packet.data(), sif_packet.size()) ||
        host.PendingSifCommandCount() != 1u) {
        std::cerr << "IOP-to-EE SIF command enqueue failed\n";
        return 11;
    }
    ps2sdk::iop::EeIopHostAdapter::SifCommandMessage sif_message;
    if (!host.TryPeekSifCommand(sif_message) || sif_message.command_id != 0x80000001u ||
        sif_message.packet != std::vector<uint8_t>(sif_packet.begin(), sif_packet.end()) ||
        host.PendingSifCommandCount() != 1u) {
        std::cerr << "IOP-to-EE SIF command peek changed queue state\n";
        return 16;
    }
    if (!host.TryPopSifCommand(sif_message) || sif_message.command_id != 0x80000001u ||
        sif_message.packet != std::vector<uint8_t>(sif_packet.begin(), sif_packet.end()) ||
        host.PendingSifCommandCount() != 0u) {
        std::cerr << "IOP-to-EE SIF command dequeue/copy failed\n";
        return 12;
    }
    if (host.sendSifCommand(0x80000001u, nullptr, 1u) ||
        host.DroppedSifCommandCount() != 1u) {
        std::cerr << "Invalid SIF command packet was not rejected\n";
        return 13;
    }
    for (std::size_t i = 0; i < ps2sdk::iop::EeIopHostAdapter::kMaxPendingSifCommands; ++i) {
        if (!host.sendSifCommand(0x80000002u, nullptr, 0u)) return 14;
    }
    if (host.sendSifCommand(0x80000003u, nullptr, 0u) ||
        host.PendingSifCommandCount() != ps2sdk::iop::EeIopHostAdapter::kMaxPendingSifCommands ||
        host.DroppedSifCommandCount() != 2u) {
        std::cerr << "SIF command queue capacity/backpressure failed\n";
        return 15;
    }
    while (host.TryPopSifCommand(sif_message)) {}
    if (!host.sendSifCommand(0x80000002u, nullptr, 0u)) return 17;
    host.ResetSifCommands();
    if (host.PendingSifCommandCount() != 0u || host.DroppedSifCommandCount() != 0u) {
        std::cerr << "SIF command queue reset failed\n";
        return 18;
    }

    const auto snapshot = iop.debugSnapshot();
    if (snapshot.services.size() != 3u) {
        std::cerr << "Expected three upstream IOP HLE services\n";
        return 5;
    }
    std::cout << "PASS: EE/IOP memory, bidirectional SIF DMA, separate CDVD image/root paths, bounded SIF command queue, guest allocation, and upstream IOP subsystem\n";
    return 0;
}
