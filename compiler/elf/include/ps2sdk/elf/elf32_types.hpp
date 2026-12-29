#pragma once

#include "ps2sdk/types.hpp"

namespace ps2sdk::elf {

// ELF Identification indices
constexpr std::size_t EI_MAG0 = 0;
constexpr std::size_t EI_MAG1 = 1;
constexpr std::size_t EI_MAG2 = 2;
constexpr std::size_t EI_MAG3 = 3;
constexpr std::size_t EI_CLASS = 4;
constexpr std::size_t EI_DATA = 5;
constexpr std::size_t EI_VERSION = 6;
constexpr std::size_t EI_NIDENT = 16;

constexpr u8 ELFMAG0 = 0x7F;
constexpr u8 ELFMAG1 = 'E';
constexpr u8 ELFMAG2 = 'L';
constexpr u8 ELFMAG3 = 'F';

constexpr u8 ELFCLASS32 = 1;
constexpr u8 ELFCLASS64 = 2;

constexpr u8 ELFDATA2LSB = 1;  // Little-endian (PS2 EE/IOP)
constexpr u8 ELFDATA2MSB = 2;

constexpr u8 EV_CURRENT = 1;

// ELF Type
constexpr u16 ET_NONE = 0;
constexpr u16 ET_REL = 1;
constexpr u16 ET_EXEC = 2;
constexpr u16 ET_DYN = 3;

// Machine
constexpr u16 EM_MIPS = 8;

// MIPS e_flags masks
constexpr u32 EF_MIPS_ARCH_MASK = 0xF0000000u;
constexpr u32 EF_MIPS_ARCH_3 = 0x20000000u;
constexpr u32 EF_MIPS_ARCH_5900 = 0x20000000u;  // PS2 EE commonly uses MIPS III / R5900 vendor flags
constexpr u32 EF_MIPS_MACH_5900 = 0x00920000u;  // Sony/Toshiba R5900 machine id

// Program Header Types
constexpr u32 PT_NULL = 0;
constexpr u32 PT_LOAD = 1;
constexpr u32 PT_DYNAMIC = 2;
constexpr u32 PT_INTERP = 3;
constexpr u32 PT_NOTE = 4;
constexpr u32 PT_PHDR = 6;

// Program Header Flags
constexpr u32 PF_X = 0x1;
constexpr u32 PF_W = 0x2;
constexpr u32 PF_R = 0x4;

// Section Header Types
constexpr u32 SHT_NULL = 0;
constexpr u32 SHT_PROGBITS = 1;
constexpr u32 SHT_SYMTAB = 2;
constexpr u32 SHT_STRTAB = 3;
constexpr u32 SHT_RELA = 4;
constexpr u32 SHT_NOBITS = 8;
constexpr u32 SHT_REL = 9;
constexpr u32 SHT_DYNSYM = 11;

// Section Header Flags
constexpr u32 SHF_WRITE = 0x1;
constexpr u32 SHF_ALLOC = 0x2;
constexpr u32 SHF_EXECINSTR = 0x4;

// Symbol Binding & Type
constexpr u8 ELF32_ST_BIND(u8 info) noexcept { return static_cast<u8>(info >> 4); }
constexpr u8 ELF32_ST_TYPE(u8 info) noexcept { return static_cast<u8>(info & 0x0F); }

constexpr u8 STT_NOTYPE = 0;
constexpr u8 STT_OBJECT = 1;
constexpr u8 STT_FUNC = 2;
constexpr u8 STT_SECTION = 3;
constexpr u8 STT_FILE = 4;

// Relocation Info
constexpr u32 ELF32_R_SYM(u32 info) noexcept { return info >> 8; }
constexpr u8 ELF32_R_TYPE(u32 info) noexcept { return static_cast<u8>(info & 0xFF); }

// Common MIPS Relocation Types
constexpr u8 R_MIPS_NONE = 0;
constexpr u8 R_MIPS_16 = 1;
constexpr u8 R_MIPS_32 = 2;
constexpr u8 R_MIPS_REL32 = 3;
constexpr u8 R_MIPS_26 = 4;
constexpr u8 R_MIPS_HI16 = 5;
constexpr u8 R_MIPS_LO16 = 6;
constexpr u8 R_MIPS_GPREL16 = 7;

// Structural sizes for ELF32
constexpr std::size_t kElf32EhdrSize = 52;
constexpr std::size_t kElf32PhdrSize = 32;
constexpr std::size_t kElf32ShdrSize = 40;
constexpr std::size_t kElf32SymSize = 16;
constexpr std::size_t kElf32RelSize = 8;
constexpr std::size_t kElf32RelaSize = 12;

}  // namespace ps2sdk::elf
