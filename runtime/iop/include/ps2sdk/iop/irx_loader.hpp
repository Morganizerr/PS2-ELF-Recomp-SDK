#pragma once

#include "ps2sdk/iop/iop_runtime.hpp"
#include "ps2sdk/types.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ps2sdk::iop {

// Documented PS2 IOP/IRX ELF32 constants (clean-room from ELF32 MIPS ABI & PS2SDK)
inline constexpr u16 kElfTypeRel      = 1u;
inline constexpr u16 kElfTypeExec     = 2u;
inline constexpr u16 kElfTypePs2Irx   = 0xFF80u;
inline constexpr u16 kElfTypePs2Irx2  = 0xFF81u;
inline constexpr u16 kElfMachineMips  = 8u;

inline constexpr u32 kShtProgBits     = 1u;
inline constexpr u32 kShtSymTab       = 2u;
inline constexpr u32 kShtStrTab       = 3u;
inline constexpr u32 kShtNoBits       = 8u;
inline constexpr u32 kShtRel          = 9u;
inline constexpr u32 kShtIopMod       = 0x70000080u;

inline constexpr u32 kShfAlloc        = 0x2u;

// Standard MIPS relocation types
inline constexpr u8 kRMipsNone        = 0u;
inline constexpr u8 kRMips32          = 2u;
inline constexpr u8 kRMips26          = 4u;
inline constexpr u8 kRMipsHi16        = 5u;
inline constexpr u8 kRMipsLo16        = 6u;

enum class IrxModuleState : u8 {
    Unloaded = 0,
    Mapped,
    Initialized,
    Failed
};

struct IrxModuleRecord {
    std::string name;
    u32 module_info_addr = 0;
    u32 base_addr = 0;
    u32 total_size = 0;
    u32 entry_addr = 0;
    u32 gp_value = 0;
    u32 text_size = 0;
    u32 data_size = 0;
    u32 bss_size = 0;
    u16 version = 0;
    u32 relocations_applied = 0;
    IrxModuleState state = IrxModuleState::Unloaded;
};

// Clean-room PS2 IOP IRX ELF32 loader (supports ET_REL and Sony PS2 IRX 0xFF80/0xFF81).
// Allocates SHF_ALLOC sections inside the 2 MiB IOP RAM, parses .iopmod (SHT_IOPMOD),
// and applies real R_MIPS_32, R_MIPS_26, R_MIPS_HI16, and R_MIPS_LO16 relocations.
// Reports unsupported relocations and invalid metadata honestly without silent stubs.
class IrxLoader {
public:
    static constexpr u32 kDefaultIrxBase = 0x00020000u;

    IrxLoader() = default;

    void Reset() {
        modules_.clear();
        next_alloc_addr_ = kDefaultIrxBase;
    }

    bool LoadFromMemory(IopRuntime& iop,
                        std::string fallback_name,
                        std::span<const u8> image,
                        IrxModuleRecord* out_record = nullptr,
                        std::string* error = nullptr) {
        const auto fail = [&](const std::string& msg) {
            if (error != nullptr) *error = msg;
            return false;
        };

        if (image.size() < 52u) return fail("IRX image shorter than ELF32 header");
        if (!fallback_name.empty() && FindByName(fallback_name) != nullptr) {
            return fail("IRX module name is already registered");
        }

        // IRX loading can fail late (for example on an unsupported relocation).
        // Perform all writes against a private IOP snapshot and commit only after
        // every section and relocation has been validated successfully. This
        // prevents a rejected module from leaving partially mapped bytes in RAM.
        IopRuntime staged_iop = iop;
        if (image[0] != 0x7Fu || image[1] != 'E' || image[2] != 'L' || image[3] != 'F') {
            return fail("Invalid ELF magic");
        }
        if (image[4] != 1u || image[5] != 1u || image[6] != 1u) {
            return fail("IRX loader requires ELF32 little-endian version 1");
        }

        const auto rd16 = [&](std::size_t off) -> u16 {
            return static_cast<u16>(image[off]) |
                   static_cast<u16>(static_cast<u16>(image[off + 1u]) << 8u);
        };
        const auto rd32 = [&](std::size_t off) -> u32 {
            return static_cast<u32>(image[off]) |
                   (static_cast<u32>(image[off + 1u]) << 8u) |
                   (static_cast<u32>(image[off + 2u]) << 16u) |
                   (static_cast<u32>(image[off + 3u]) << 24u);
        };

        const u16 e_type = rd16(16u);
        if (e_type != kElfTypeRel && e_type != kElfTypePs2Irx && e_type != kElfTypePs2Irx2) {
            return fail("IRX loader requires ET_REL or PS2 IRX ELF type (0xFF80/0xFF81)");
        }
        if (rd16(18u) != kElfMachineMips) return fail("ELF machine is not MIPS");
        if (rd32(20u) != 1u) return fail("Unsupported ELF version");

        const u32 e_entry = rd32(24u);
        const u32 e_shoff = rd32(32u);
        const u16 e_shentsize = rd16(46u);
        const u16 e_shnum = rd16(48u);
        if (e_shnum == 0u || e_shentsize < 40u) {
            return fail("Invalid ELF32 section header metadata");
        }
        const u64 sh_table_end = static_cast<u64>(e_shoff) + static_cast<u64>(e_shentsize) * e_shnum;
        if (sh_table_end > image.size()) {
            return fail("ELF32 section header table exceeds image bounds");
        }

        struct SectionInfo {
            u32 type = 0;
            u32 flags = 0;
            u32 addr = 0;
            u32 offset = 0;
            u32 size = 0;
            u32 link = 0;
            u32 info = 0;
            u32 addralign = 1;
            u32 entsize = 0;
            u32 loaded_addr = 0;
            bool mapped = false;
        };

        std::vector<SectionInfo> sections(e_shnum);
        for (u16 i = 0; i < e_shnum; ++i) {
            const std::size_t sh = static_cast<std::size_t>(e_shoff) +
                                   static_cast<std::size_t>(i) * e_shentsize;
            auto& s = sections[i];
            s.type = rd32(sh + 4u);
            s.flags = rd32(sh + 8u);
            s.addr = rd32(sh + 12u);
            s.offset = rd32(sh + 16u);
            s.size = rd32(sh + 20u);
            s.link = rd32(sh + 24u);
            s.info = rd32(sh + 28u);
            s.addralign = std::max<u32>(1u, rd32(sh + 32u));
            s.entsize = rd32(sh + 36u);
        }

        // Validate and compute sequential aligned placement in IOP RAM for SHF_ALLOC sections.
        const u32 alloc_base = AlignUp(next_alloc_addr_, 16u);
        u32 cursor = alloc_base;
        for (auto& s : sections) {
            if ((s.flags & kShfAlloc) == 0u || s.size == 0u) continue;
            if (s.type != kShtNoBits && static_cast<u64>(s.offset) + s.size > image.size()) {
                return fail("Allocated section exceeds IRX image bounds");
            }
            const u32 align = std::min<u32>(std::max<u32>(s.addralign, 4u), 256u);
            if ((align & (align - 1u)) != 0u) {
                return fail("Section alignment is not a power of two");
            }
            cursor = AlignUp(cursor, align);
            std::size_t phys = 0;
            if (!IopRuntime::TranslateRamAddress(cursor, s.size, &phys)) {
                return fail("IRX sections exceed 2 MiB IOP RAM");
            }
            s.loaded_addr = cursor;
            s.mapped = true;
            cursor += s.size;
        }
        const u32 total_size = cursor - alloc_base;
        if (total_size == 0u) {
            return fail("IRX contains no allocatable sections");
        }

        // Copy PROGBITS/other initialized sections and zero-fill NOBITS (.bss).
        std::vector<u8> zeros;
        for (const auto& s : sections) {
            if (!s.mapped) continue;
            if (s.type == kShtNoBits) {
                zeros.assign(s.size, 0u);
                if (!staged_iop.WriteBytes(s.loaded_addr, zeros)) {
                    return fail("Failed to zero-fill BSS section in IOP RAM");
                }
            } else {
                const auto src_span = image.subspan(s.offset, s.size);
                if (!staged_iop.WriteBytes(s.loaded_addr, src_span)) {
                    return fail("Failed to copy section bytes into IOP RAM");
                }
            }
        }

        // Parse .iopmod section (SHT_IOPMOD = 0x70000080) if present.
        IrxModuleRecord rec;
        rec.name = fallback_name.empty() ? "unnamed_irx" : std::move(fallback_name);
        rec.base_addr = alloc_base;
        rec.total_size = total_size;
        rec.entry_addr = alloc_base + e_entry;

        for (const auto& s : sections) {
            if (s.type == kShtIopMod) {
                if (s.size < 28u || static_cast<u64>(s.offset) + s.size > image.size()) {
                    return fail("Invalid SHT_IOPMOD section bounds");
                }
                const u32 mod_off = s.offset;
                rec.module_info_addr = rd32(mod_off + 0u);
                const u32 iop_entry  = rd32(mod_off + 4u);
                rec.gp_value         = rd32(mod_off + 8u);
                rec.text_size        = rd32(mod_off + 12u);
                rec.data_size        = rd32(mod_off + 16u);
                rec.bss_size         = rd32(mod_off + 20u);
                rec.version          = rd16(mod_off + 24u);
                rec.entry_addr = (iop_entry != 0xFFFFFFFFu) ? (alloc_base + iop_entry) : rec.entry_addr;
                if (rec.gp_value != 0u) rec.gp_value = alloc_base + rec.gp_value;
                if (s.size > 26u) {
                    std::string mod_name;
                    for (std::size_t k = 26u; k < s.size; ++k) {
                        const char ch = static_cast<char>(image[mod_off + k]);
                        if (ch == '\0') break;
                        mod_name.push_back(ch);
                    }
                    if (!mod_name.empty()) rec.name = std::move(mod_name);
                }
                break;
            }
        }
        if (FindByName(rec.name) != nullptr) {
            return fail("IRX module name from .iopmod is already registered");
        }

        // Apply MIPS SHT_REL relocations targeting mapped sections.
        u32 reloc_count = 0;
        for (const auto& rel_sec : sections) {
            if (rel_sec.type != kShtRel) continue;
            if (rel_sec.info >= sections.size()) {
                return fail("SHT_REL target section index out of range");
            }
            const auto& target = sections[rel_sec.info];
            if (!target.mapped) continue;
            if (rel_sec.link >= sections.size() || sections[rel_sec.link].type != kShtSymTab) {
                return fail("SHT_REL missing valid SHT_SYMTAB link");
            }
            const auto& symtab = sections[rel_sec.link];
            if (symtab.entsize < 16u || (symtab.size % symtab.entsize) != 0u) {
                return fail("SHT_SYMTAB has invalid ELF32 symbol entry size");
            }
            const u32 sym_entsize = symtab.entsize;
            if (static_cast<u64>(symtab.offset) + symtab.size > image.size()) {
                return fail("SHT_SYMTAB exceeds IRX image bounds");
            }
            if (rel_sec.entsize < 8u) {
                return fail("SHT_REL has invalid ELF32 relocation entry size");
            }
            const u32 rel_entsize = rel_sec.entsize;
            if (static_cast<u64>(rel_sec.offset) + rel_sec.size > image.size()) {
                return fail("SHT_REL exceeds IRX image bounds");
            }
            if ((rel_sec.size % rel_entsize) != 0u) {
                return fail("SHT_REL size is not a multiple of its entry size");
            }

            struct PendingHi16 {
                u32 loc = 0;
                u32 word = 0;
                u32 sym_val = 0;
                u32 sym_index = 0;
            };
            std::vector<PendingHi16> pending_hi16;

            for (u32 off = 0; off + rel_entsize <= rel_sec.size; off += rel_entsize) {
                const std::size_t rpos = static_cast<std::size_t>(rel_sec.offset) + off;
                const u32 r_offset = rd32(rpos);
                const u32 r_info = rd32(rpos + 4u);
                const u8 r_type = static_cast<u8>(r_info & 0xFFu);
                const u32 sym_idx = r_info >> 8u;

                if (static_cast<u64>(r_offset) + 4u > target.size) {
                    return fail("Relocation offset outside target section");
                }
                const u64 sym_entry_offset = static_cast<u64>(sym_idx) * sym_entsize;
                if (sym_entry_offset + 16u > symtab.size) {
                    return fail("Relocation symbol index exceeds linked symbol table");
                }
                const u64 sym_pos = static_cast<u64>(symtab.offset) + sym_entry_offset;
                if (sym_pos + 16u > image.size()) {
                    return fail("Relocation symbol entry exceeds IRX image bounds");
                }
                const u32 st_value = rd32(static_cast<std::size_t>(sym_pos) + 4u);
                const u16 st_shndx = rd16(static_cast<std::size_t>(sym_pos) + 14u);

                u32 S = alloc_base + st_value;
                if (st_shndx > 0u && st_shndx < sections.size() && sections[st_shndx].mapped) {
                    S = sections[st_shndx].loaded_addr + st_value;
                }

                const u32 loc = target.loaded_addr + r_offset;
                if ((loc & 3u) != 0u) return fail("Unaligned MIPS relocation address");
                u32 word = staged_iop.Read32(loc);

                switch (r_type) {
                    case kRMipsNone:
                        break;
                    case kRMips32:
                        word += S;
                        staged_iop.Write32(loc, word);
                        ++reloc_count;
                        break;
                    case kRMips26: {
                        const u32 target_addr = (((word & 0x03FFFFFFu) << 2u) + S) & 0x0FFFFFFCu;
                        word = (word & 0xFC000000u) | (target_addr >> 2u);
                        staged_iop.Write32(loc, word);
                        ++reloc_count;
                        break;
                    }
                    case kRMipsHi16:
                        pending_hi16.push_back(PendingHi16{loc, word, S, sym_idx});
                        break;
                    case kRMipsLo16: {
                        const i32 lo_s = static_cast<i16>(word & 0xFFFFu);
                        const u32 new_lo = static_cast<u32>(lo_s + static_cast<i32>(S)) & 0xFFFFu;
                        staged_iop.Write32(loc, (word & 0xFFFF0000u) | new_lo);
                        ++reloc_count;
                        // A LO16 relocation pairs only with pending HI16 relocations
                        // for the same symbol. Multiple symbols may have interleaved
                        // HI16 entries in one relocation section.
                        auto pending = pending_hi16.begin();
                        while (pending != pending_hi16.end()) {
                            if (pending->sym_index != sym_idx) {
                                ++pending;
                                continue;
                            }
                            const i32 ahl = (static_cast<i32>(pending->word & 0xFFFFu) << 16) + lo_s;
                            const u32 adjusted_hi = static_cast<u32>(
                                ahl + static_cast<i32>(pending->sym_val) + 0x8000) >> 16u;
                            staged_iop.Write32(pending->loc,
                                (pending->word & 0xFFFF0000u) | (adjusted_hi & 0xFFFFu));
                            ++reloc_count;
                            pending = pending_hi16.erase(pending);
                        }
                        break;
                    }
                    default:
                        return fail("Unsupported MIPS relocation type: " + std::to_string(r_type));
                }
            }
            if (!pending_hi16.empty()) {
                return fail("Unpaired R_MIPS_HI16 relocation in IRX section");
            }
        }

        rec.relocations_applied = reloc_count;
        rec.state = IrxModuleState::Mapped;
        iop = std::move(staged_iop);
        next_alloc_addr_ = AlignUp(cursor, 16u);
        modules_.push_back(rec);
        if (out_record != nullptr) *out_record = rec;
        return true;
    }

    [[nodiscard]] const IrxModuleRecord* FindByName(std::string_view name) const noexcept {
        for (const auto& m : modules_) {
            if (m.name == name) return &m;
        }
        return nullptr;
    }

    [[nodiscard]] const std::vector<IrxModuleRecord>& Modules() const noexcept { return modules_; }

private:
    static constexpr u32 AlignUp(u32 v, u32 a) noexcept {
        return (v + (a - 1u)) & ~(a - 1u);
    }

    std::vector<IrxModuleRecord> modules_;
    u32 next_alloc_addr_ = kDefaultIrxBase;
};

}  // namespace ps2sdk::iop
