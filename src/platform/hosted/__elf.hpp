#pragma once

#include <cstdint>

// Segment & dynamic tag constants
inline constexpr std::uint32_t PT_LOAD    = 1;
inline constexpr std::uint32_t PT_DYNAMIC = 2;

inline constexpr std::int64_t  DT_NULL     = 0;
inline constexpr std::int64_t  DT_HASH     = 4;
inline constexpr std::int64_t  DT_STRTAB   = 5;
inline constexpr std::int64_t  DT_SYMTAB   = 6;
inline constexpr std::int64_t  DT_GNU_HASH = 0x6ffffef5;

// 64-bit ELF structures (x86_64, AArch64, RV64)
struct Elf64_Ehdr {
    unsigned char e_ident[16];
    std::uint16_t e_type;
    std::uint16_t e_machine;
    std::uint32_t e_version;
    std::uint64_t e_entry;
    std::uint64_t e_phoff;
    std::uint64_t e_shoff;
    std::uint32_t e_flags;
    std::uint16_t e_ehsize;
    std::uint16_t e_phentsize;
    std::uint16_t e_phnum;
    std::uint16_t e_shentsize;
    std::uint16_t e_shnum;
    std::uint16_t e_shstrndx;
};

struct Elf64_Phdr {
    std::uint32_t p_type;
    std::uint32_t p_flags;
    std::uint64_t p_offset;
    std::uint64_t p_vaddr;
    std::uint64_t p_paddr;
    std::uint64_t p_filesz;
    std::uint64_t p_memsz;
    std::uint64_t p_align;
};

struct Elf64_Dyn {
    std::int64_t d_tag;
    union {
        std::uint64_t d_val;
        std::uint64_t d_ptr;
    } d_un;
};

struct Elf64_Sym {
    std::uint32_t st_name;
    unsigned char st_info;
    unsigned char st_other;
    std::uint16_t st_shndx;
    std::uint64_t st_value;
    std::uint64_t st_size;
};

// 32-bit ELF structures (i386, ARMv7, RV32) — note different field order in Phdr/Sym!
struct Elf32_Ehdr {
    unsigned char e_ident[16];
    std::uint16_t e_type;
    std::uint16_t e_machine;
    std::uint32_t e_version;
    std::uint32_t e_entry;
    std::uint32_t e_phoff;
    std::uint32_t e_shoff;
    std::uint32_t e_flags;
    std::uint16_t e_ehsize;
    std::uint16_t e_phentsize;
    std::uint16_t e_phnum;
    std::uint16_t e_shentsize;
    std::uint16_t e_shnum;
    std::uint16_t e_shstrndx;
};

struct Elf32_Phdr {
    std::uint32_t p_type;
    std::uint32_t p_offset;
    std::uint32_t p_vaddr;
    std::uint32_t p_paddr;
    std::uint32_t p_filesz;
    std::uint32_t p_memsz;
    std::uint32_t p_flags; // Moved to after p_memsz in 32-bit ELF
    std::uint32_t p_align;
};

struct Elf32_Dyn {
    std::int32_t d_tag;
    union {
        std::uint32_t d_val;
        std::uint32_t d_ptr;
    } d_un;
};

struct Elf32_Sym {
    std::uint32_t st_name;
    std::uint32_t st_value; // Appears before st_info/st_other/st_shndx in 32-bit ELF
    std::uint32_t st_size;
    unsigned char st_info;
    unsigned char st_other;
    std::uint16_t st_shndx;
};

// Pointer-width alias so your parser code stays identical on 32-bit and 64-bit
#if UINTPTR_MAX == UINT64_MAX
using Elf_Ehdr = Elf64_Ehdr;
using Elf_Phdr = Elf64_Phdr;
using Elf_Dyn  = Elf64_Dyn;
using Elf_Sym  = Elf64_Sym;
#else
using Elf_Ehdr = Elf32_Ehdr;
using Elf_Phdr = Elf32_Phdr;
using Elf_Dyn  = Elf32_Dyn;
using Elf_Sym  = Elf32_Sym;
#endif