#include "ps2sdk/ee/ee_runtime.hpp"
#include "ps2sdk/homelab/disc_session.hpp"
#include "ps2sdk/homelab/ee_syscalls.hpp"
#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/iop/irx_loader.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

using ps2sdk::u16;
using ps2sdk::u32;
using ps2sdk::u8;

void AppendU16(std::vector<u8>& buf, u16 v) {
    buf.push_back(static_cast<u8>(v & 0xFFu));
    buf.push_back(static_cast<u8>((v >> 8u) & 0xFFu));
}

void AppendU32(std::vector<u8>& buf, u32 v) {
    for (int i = 0; i < 4; ++i) {
        buf.push_back(static_cast<u8>((v >> (i * 8)) & 0xFFu));
    }
}

void AppendShdr(std::vector<u8>& buf, u32 name, u32 type, u32 flags, u32 addr,
                u32 offset, u32 size, u32 link, u32 info, u32 align, u32 entsize) {
    AppendU32(buf, name);
    AppendU32(buf, type);
    AppendU32(buf, flags);
    AppendU32(buf, addr);
    AppendU32(buf, offset);
    AppendU32(buf, size);
    AppendU32(buf, link);
    AppendU32(buf, info);
    AppendU32(buf, align);
    AppendU32(buf, entsize);
}

// Builds a minimal valid PS2 IRX (e_type = 0xFF80) ELF32 image with:
//   0: SHN_UNDEF
//   1: .text   (PROGBITS, ALLOC): lui $a0, 0; addiu $a0, $a0, 0; jal 0; jr $ra; .word 0
//   2: .data   (PROGBITS, ALLOC): 4 bytes (0x12345678)
//   3: .bss    (NOBITS, ALLOC):   16 bytes
//   4: .iopmod (SHT_IOPMOD):      name="test_mod", version=0x0102, entry=0
//   5: .symtab (SHT_SYMTAB):      sym0=UNDEF, sym1=section .text, sym2=section .data
//   6: .rel.text (SHT_REL):       HI16+LO16 -> .data, R_MIPS_26 -> .text+0x0C, R_MIPS_32 -> .data
std::vector<u8> BuildSyntheticIrx(u8 override_reloc_type = 0u, bool drop_lo16 = false) {
    std::vector<u8> img(52u, 0u);  // ELF header placeholder

    // Section 1: .text (20 bytes)
    const u32 text_off = static_cast<u32>(img.size());
    AppendU32(img, 0x3C040000u);  // +0x00: lui $a0, 0        (HI16 -> .data)
    AppendU32(img, 0x24840000u);  // +0x04: addiu $a0, $a0, 0 (LO16 -> .data)
    AppendU32(img, 0x0C000003u);  // +0x08: jal 0x0C          (R_MIPS_26 -> .text + 0x0C)
    AppendU32(img, 0x03E00008u);  // +0x0C: jr $ra
    AppendU32(img, 0x00000000u);  // +0x10: .word 0           (R_MIPS_32 -> .data)
    const u32 text_sz = static_cast<u32>(img.size()) - text_off;

    // Section 2: .data (4 bytes)
    const u32 data_off = static_cast<u32>(img.size());
    AppendU32(img, 0x12345678u);
    const u32 data_sz = 4u;

    // Section 4: .iopmod (40 bytes)
    const u32 iopmod_off = static_cast<u32>(img.size());
    AppendU32(img, 0u);           // moduleinfo
    AppendU32(img, 0u);           // entry offset 0
    AppendU32(img, 0x10u);        // gp_value offset
    AppendU32(img, text_sz);      // text_size
    AppendU32(img, data_sz);      // data_size
    AppendU32(img, 16u);          // bss_size
    AppendU16(img, 0x0102u);      // version
    const char mod_name[] = "test_mod";
    for (char c : mod_name) img.push_back(static_cast<u8>(c));
    while (img.size() < iopmod_off + 40u) img.push_back(0u);
    const u32 iopmod_sz = 40u;

    // Section 5: .symtab (3 symbols * 16 bytes)
    const u32 sym_off = static_cast<u32>(img.size());
    auto append_sym = [&](u32 value, u16 shndx) {
        AppendU32(img, 0u);      // st_name
        AppendU32(img, value);   // st_value
        AppendU32(img, 0u);      // st_size
        img.push_back(0u);       // st_info
        img.push_back(0u);       // st_other
        AppendU16(img, shndx);   // st_shndx
    };
    append_sym(0u, 0u);  // sym0: UNDEF
    append_sym(0u, 1u);  // sym1: .text
    append_sym(0u, 2u);  // sym2: .data
    const u32 sym_sz = 3u * 16u;

    // Section 6: .rel.text
    const u32 rel_off = static_cast<u32>(img.size());
    auto append_rel = [&](u32 r_offset, u32 sym_idx, u8 type) {
        AppendU32(img, r_offset);
        AppendU32(img, (sym_idx << 8u) | type);
    };
    append_rel(0x00u, 2u, ps2sdk::iop::kRMipsHi16);
    if (!drop_lo16) {
        append_rel(0x04u, 2u, ps2sdk::iop::kRMipsLo16);
    }
    append_rel(0x08u, 1u, ps2sdk::iop::kRMips26);
    append_rel(0x10u, 2u, override_reloc_type ? override_reloc_type : ps2sdk::iop::kRMips32);
    const u32 rel_sz = static_cast<u32>(img.size()) - rel_off;

    // Section header table
    const u32 shoff = static_cast<u32>(img.size());
    AppendShdr(img, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    AppendShdr(img, 0, ps2sdk::iop::kShtProgBits, ps2sdk::iop::kShfAlloc, 0, text_off, text_sz, 0, 0, 16, 0);
    AppendShdr(img, 0, ps2sdk::iop::kShtProgBits, ps2sdk::iop::kShfAlloc, 0, data_off, data_sz, 0, 0, 16, 0);
    AppendShdr(img, 0, ps2sdk::iop::kShtNoBits, ps2sdk::iop::kShfAlloc, 0, 0, 16, 0, 0, 16, 0);
    AppendShdr(img, 0, ps2sdk::iop::kShtIopMod, 0, 0, iopmod_off, iopmod_sz, 0, 0, 4, 0);
    AppendShdr(img, 0, ps2sdk::iop::kShtSymTab, 0, 0, sym_off, sym_sz, 0, 1, 4, 16);
    AppendShdr(img, 0, ps2sdk::iop::kShtRel, 0, 0, rel_off, rel_sz, 5, 1, 4, 8);

    // Fill ELF32 header
    img[0] = 0x7Fu; img[1] = 'E'; img[2] = 'L'; img[3] = 'F';
    img[4] = 1u;    img[5] = 1u;  img[6] = 1u;
    const auto wr16 = [&](std::size_t o, u16 v) {
        img[o] = static_cast<u8>(v & 0xFFu);
        img[o + 1u] = static_cast<u8>((v >> 8u) & 0xFFu);
    };
    const auto wr32 = [&](std::size_t o, u32 v) {
        for (int i = 0; i < 4; ++i) img[o + static_cast<std::size_t>(i)] = static_cast<u8>((v >> (i * 8)) & 0xFFu);
    };
    wr16(16u, ps2sdk::iop::kElfTypePs2Irx);
    wr16(18u, ps2sdk::iop::kElfMachineMips);
    wr32(20u, 1u);
    wr32(24u, 0u);     // e_entry
    wr32(32u, shoff);  // e_shoff
    wr16(40u, 52u);    // e_ehsize
    wr16(46u, 40u);    // e_shentsize
    wr16(48u, 7u);     // e_shnum
    return img;
}

void TestIrxLoaderAndRelocations() {
    ps2sdk::iop::IopRuntime iop;
    ps2sdk::iop::IrxLoader loader;

    const auto irx = BuildSyntheticIrx();
    ps2sdk::iop::IrxModuleRecord rec;
    std::string err;
    assert(loader.LoadFromMemory(iop, "fallback", irx, &rec, &err));
    assert(rec.name == "test_mod");
    assert(rec.version == 0x0102u);
    assert(rec.base_addr == ps2sdk::iop::IrxLoader::kDefaultIrxBase);
    assert(rec.entry_addr == rec.base_addr);
    assert(rec.relocations_applied == 4u);
    assert(loader.FindByName("test_mod") != nullptr);

    // .text placed at base (0x00020000), size 20 -> next 16-byte aligned .data is 0x00020020
    const u32 data_addr = rec.base_addr + 0x20u;
    assert(iop.Read32(data_addr) == 0x12345678u);
    assert(iop.Read32(rec.base_addr + 0x10u) == data_addr);  // R_MIPS_32 patched

    const u32 expected_hi = (data_addr + 0x8000u) >> 16u;
    const u32 expected_lo = data_addr & 0xFFFFu;
    assert((iop.Read32(rec.base_addr + 0x00u) & 0xFFFFu) == expected_hi);  // HI16
    assert((iop.Read32(rec.base_addr + 0x04u) & 0xFFFFu) == expected_lo);  // LO16

    const u32 expected_jal_target = rec.base_addr + 0x0Cu;
    assert(((iop.Read32(rec.base_addr + 0x08u) & 0x03FFFFFFu) << 2u) == (expected_jal_target & 0x0FFFFFFCu));

    // Negative tests: bad magic, unsupported relocation, unpaired HI16
    std::vector<u8> bad_magic(64u, 0u);
    assert(!loader.LoadFromMemory(iop, "bad", bad_magic, nullptr, &err));

    const auto bad_rel = BuildSyntheticIrx(99u, false);
    assert(!loader.LoadFromMemory(iop, "bad_rel", bad_rel, nullptr, &err));

    const auto bad_hi = BuildSyntheticIrx(0u, true);
    assert(!loader.LoadFromMemory(iop, "bad_hi", bad_hi, nullptr, &err));

    std::cout << "[PASS] IRX ET_REL loader, .iopmod, MIPS relocations, and error paths\n";
}

void TestDiscSessionNormalization() {
    assert(ps2sdk::homelab::DiscSession::NormalizePs2Path("cdrom0:\\SLUS_202.51;1") == "SLUS_202.51");
    assert(ps2sdk::homelab::DiscSession::NormalizePs2Path("CDROM:/MODULES/SIO2MAN.IRX;1") == "MODULES/SIO2MAN.IRX");
    assert(ps2sdk::homelab::DiscSession::NormalizePs2Path("CdRoM0:\\IOP\\SIO2MAN.IRX;1") == "IOP/SIO2MAN.IRX");
    ps2sdk::homelab::DiscSession ds;
    assert(!ds.IsOpen());
    assert(!ds.HasFile("SLUS_202.51"));
    std::vector<u8> out;
    std::string err;
    assert(!ds.ReadFile("SLUS_202.51", out, &err));
    assert(!err.empty());
    std::cout << "[PASS] DiscSession PS2 path normalization and closed-disc safety\n";
}

void TestEeSyscallsAndRpcRegression() {
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::homelab::EeSyscallDispatcher sys;

    // InitMainThread with stack=-1 must return aligned top-of-RAM (never wrap below .text)
    ee.SetGprU32(4, 0x00280000u);
    ee.SetGprU32(5, 0xFFFFFFFFu);
    ee.SetGprU32(6, 0x00100000u);
    assert(sys.Dispatch(ee, 0x00100040u, 0x3Cu).handled);
    assert(ee.GetGprU32(2) == 0x01FFFF00u);

    // ReferThreadStatus (0x30), Deci2Call (0x7C), SifStopDma (0x6B)
    ee.SetGprU32(4, 0u);
    ee.SetGprU32(5, 0x00200000u);
    assert(sys.Dispatch(ee, 0x00101fe4u, 0x30u).handled);
    assert(sys.Dispatch(ee, 0x00102514u, 0x7Cu).handled);
    assert(ee.GetGprU32(2) == 0xFFFFFFFFu);
    assert(sys.Dispatch(ee, 0x001023b4u, 0x6Bu).handled);
    assert(ee.GetGprU32(2) == 0u);
    assert(sys.UnhandledCount() == 0u);

    std::cout << "[PASS] EE syscall & RPC regression checks\n";
}


void TestWiredIopRpcAndIrxLoader() {
    ps2sdk::ee::EeRuntime ee;
    ps2sdk::iop::IopRuntime iop;
    ps2sdk::iop::IrxLoader irx_loader;
    ps2sdk::homelab::DiscSession disc;
    ps2sdk::homelab::IopRpcHle rpc;

    // 1. Bind LOADFILE (0x80000006)
    const u32 cli = 0x0026d448u;
    const u32 bind_res = rpc.HandleBind(ee, cli, ps2sdk::homelab::kSidLoadFile).handled ? 1u : 0u;
    assert(bind_res == 1u);
    const u32 srv = ee.Read32(cli + 0x24u);

    // 2. Unattached LOADFILE call must stay honestly unsupported (never fabricate mod_id)
    const u32 pkt = 0x00268b80u;
    const u32 recv = 0x0026e000u;
    ee.Write32(pkt + 0x1Cu, cli);
    ee.Write32(pkt + 0x20u, 0u);     // fno
    ee.Write32(pkt + 0x24u, 0u);     // send_size
    ee.Write32(pkt + 0x28u, recv);
    ee.Write32(pkt + 0x2Cu, 8u);     // rsize
    ee.Write32(pkt + 0x34u, srv);
    const auto unsup = rpc.HandleCall(ee, pkt);
    assert(!unsup.supported);
    assert(rpc.UnsupportedCallCount() == 1u);

    // 3. Attach IOP + IrxLoader + DiscSession and load synthetic IRX through IopRpcHle
    rpc.AttachDiscSession(&disc);
    rpc.AttachIopLoader(&iop, &irx_loader);
    const auto irx = BuildSyntheticIrx();
    u32 mod_id = 0u;
    ps2sdk::iop::IrxModuleRecord rec;
    std::string err;
    assert(rpc.LoadModuleBytes("cdrom0:\\MODULES\\TEST.IRX;1", irx, &mod_id, &rec, &err));
    assert(mod_id == 1u);
    assert(rpc.LoadedModuleCount() == 1u);
    assert(rec.name == "test_mod");
    assert(rec.relocations_applied == 4u);
    assert(irx_loader.FindByName("test_mod") != nullptr);

    // 4. Attempting to load from closed disc must fail honestly
    assert(!rpc.LoadModuleFromDisc("cdrom0:\\MODULES\\TEST.IRX;1", &mod_id, nullptr, &err));
    assert(!err.empty());

    // A real LOADFILE request with a path is counted and reports the disc-read failure.
    const char missing_path[] = "cdrom0:\\MODULES\\MISSING.IRX;1";
    for (std::size_t i = 0; i < sizeof(missing_path); ++i) {
        ee.Write8(pkt + 0x40u + static_cast<u32>(i), static_cast<u8>(missing_path[i]));
    }
    ee.Write32(pkt + 0x20u, 0u);
    ee.Write32(pkt + 0x24u, static_cast<u32>(sizeof(missing_path)));
    const auto missing = rpc.HandleCall(ee, pkt);
    assert(!missing.supported);
    assert(rpc.LoadFileRequestCount() == 1u);
    assert(rpc.LoadFileFailureCount() == 1u);
    assert(rpc.LastLoadFilePath() == missing_path);
    assert(!rpc.LastLoadFileError().empty());

    // 5. LOADFILE fno=0xFF init/sync handshake succeeds without fabricating a module ID
    const u32 sema_addr = cli + 0x08u;
    ee.Write32(sema_addr, 7u);
    ee.Write32(pkt + 0x20u, 0xFFu);  // fno = 0xFF (no module path payload)
    ee.Write32(pkt + 0x24u, 0u);     // send_size = 0
    ee.Write32(recv, 0xDEADBEEFu);
    const auto hs = rpc.HandleCall(ee, pkt);
    assert(hs.handled && hs.supported);
    assert(hs.sema_to_signal == 7u);
    assert(ee.Read32(recv) == 0u);
    assert(rpc.CallCount() == 1u);
    assert(rpc.LoadedModuleCount() == 1u);

    // 6. SifSetDma len=2 forwards sdd[0] as ext_send_buf and routes sdd[1] RPC packet
    ps2sdk::homelab::EeSyscallDispatcher sys;
    const u32 sdd_base = 0x00270000u;
    const u32 send_buf = 0x00271000u;
    const char path[] = "cdrom0:\\MODULES\\NONEXIST.IRX;1";
    for (std::size_t i = 0; i < sizeof(path); ++i) {
        ee.Write8(send_buf + static_cast<u32>(i), static_cast<u8>(path[i]));
    }
    const u32 pkt2 = 0x00272000u;
    ee.Write32(pkt2 + 0x08u, ps2sdk::homelab::kSifCmdCallRpc);
    ee.Write32(pkt2 + 0x1Cu, cli);
    ee.Write32(pkt2 + 0x20u, 0u);
    ee.Write32(pkt2 + 0x24u, static_cast<u32>(sizeof(path)));
    ee.Write32(pkt2 + 0x28u, recv);
    ee.Write32(pkt2 + 0x2Cu, 8u);
    ee.Write32(pkt2 + 0x34u, 0x80010006u);
    // sdd[0] = send buffer, sdd[1] = RPC call packet
    ee.Write32(sdd_base + 0u, send_buf);
    ee.Write32(sdd_base + 4u, 0u);
    ee.Write32(sdd_base + 8u, static_cast<u32>(sizeof(path)));
    ee.Write32(sdd_base + 12u, 0u);
    ee.Write32(sdd_base + 16u, pkt2);
    ee.Write32(sdd_base + 20u, 0u);
    ee.Write32(sdd_base + 24u, 64u);
    ee.Write32(sdd_base + 28u, 0x44u);
    ee.SetGprU32(4, sdd_base);
    ee.SetGprU32(5, 2u);
    assert(sys.Dispatch(ee, 0x00100200u, 0x77u).handled);
    assert(sys.LastSifDmaSummary().find("ext_src=0x00271000") != std::string::npos);

    std::cout << "[PASS] Wired IopRpcHle + DiscSession + IrxLoader (honest LOADFILE + fno=0xFF + len=2 DMA)\n";
}
}  // namespace

int main() {
    TestIrxLoaderAndRelocations();
    TestDiscSessionNormalization();
    TestEeSyscallsAndRpcRegression();
    TestWiredIopRpcAndIrxLoader();
    std::cout << "ALL v0.11.3 INTEGRATION TESTS PASSED!\n";
    return 0;
}
