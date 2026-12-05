#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

#include "__elf.hpp"
#include "platform/hosted/interface.hpp"

struct AuxvEntry {
    std::uintptr_t type;
    std::uintptr_t val;
};

inline constexpr std::uintptr_t AT_NULL         = 0;
inline constexpr std::uintptr_t AT_SYSINFO_EHDR = 33;

[[nodiscard]] std::uintptr_t find_vdso_base() noexcept {
    auto envp = __orig_environ;
    if (!envp) return 0;
    while (*envp != nullptr) { ++envp; }
    for (auto const* auxv = reinterpret_cast<AuxvEntry const*>(envp + 1);
         auxv->type != AT_NULL; ++auxv) {
        if (auxv->type == AT_SYSINFO_EHDR) { return auxv->val; }
    }
    return 0;
}

[[nodiscard]] void*
resolve_vdso_symbol(std::uintptr_t vdso_base, std::string_view target_name) noexcept {
    if (!vdso_base) return nullptr;

    auto const* ehdr = reinterpret_cast<Elf_Ehdr const*>(vdso_base);
    if (std::memcmp(
            ehdr->e_ident,
            "\x7f"
            "ELF",
            4
        )
        != 0) {
        return nullptr;
    }

    std::span const phdrs{
        reinterpret_cast<Elf_Phdr const*>(vdso_base + ehdr->e_phoff), ehdr->e_phnum
    };

    Elf_Dyn const* dyn       = nullptr;
    std::uintptr_t load_bias = 0;
    bool found_load          = false;

    for (auto const& phdr: phdrs) {
        if (phdr.p_type == PT_LOAD && !found_load) {
            load_bias  = vdso_base - phdr.p_vaddr;
            found_load = true;
        } else if (phdr.p_type == PT_DYNAMIC) {
            dyn = reinterpret_cast<Elf_Dyn const*>(vdso_base + phdr.p_offset);
        }
    }
    if (!dyn || !found_load) return nullptr;

    Elf_Sym const* symtab          = nullptr;
    char const* strtab             = nullptr;
    std::uint32_t const* sysv_hash = nullptr;
    std::uint32_t const* gnu_hash  = nullptr;

    for (; dyn->d_tag != DT_NULL; ++dyn) {
        switch (dyn->d_tag) {
        case DT_SYMTAB:
            symtab = reinterpret_cast<Elf_Sym const*>(load_bias + dyn->d_un.d_ptr);
            break;
        case DT_STRTAB: strtab = reinterpret_cast<char const*>(load_bias + dyn->d_un.d_ptr); break;
        case DT_HASH:
            sysv_hash = reinterpret_cast<std::uint32_t const*>(load_bias + dyn->d_un.d_ptr);
            break;
        case DT_GNU_HASH:
            gnu_hash = reinterpret_cast<std::uint32_t const*>(load_bias + dyn->d_un.d_ptr);
            break;
        default: break;
        }
    }
    if (!symtab || !strtab) return nullptr;

    std::size_t num_syms = 0;
    if (sysv_hash) {
        num_syms = sysv_hash[1];
    } else if (gnu_hash) {
        std::uint32_t const nbuckets  = gnu_hash[0];
        std::uint32_t const symoffset = gnu_hash[1];
        std::uint32_t const bloom_sz  = gnu_hash[2];

        auto const* bloom_end = reinterpret_cast<std::uintptr_t const*>(&gnu_hash[4]) + bloom_sz;
        std::span const buckets{reinterpret_cast<std::uint32_t const*>(bloom_end), nbuckets};
        std::uint32_t const* chains = buckets.data() + nbuckets;

        std::uint32_t max_sym = 0;
        for (std::uint32_t b: buckets) {
            if (b > max_sym) max_sym = b;
        }
        if (max_sym >= symoffset) {
            while ((chains[max_sym - symoffset] & 1u) == 0) { ++max_sym; }
            num_syms = max_sym + 1;
        }
    }

    std::span const syms{symtab, num_syms};
    for (auto const& sym: syms.subspan(num_syms > 0 ? 1 : 0)) {
        if (sym.st_name != 0 && sym.st_value != 0) {
            if (std::string_view{strtab + sym.st_name} == target_name) {
                return reinterpret_cast<void*>(load_bias + sym.st_value);
            }
        }
    }

    return nullptr;
}

[[gnu::constructor(100), gnu::used]] void __init_vdso() {
    auto base            = find_vdso_base();
    __vdso_clock_gettime = reinterpret_cast<decltype(__vdso_clock_gettime)>(
        resolve_vdso_symbol(base, "__vdso_clock_gettime")
    );
}

constinit int (*__vdso_clock_gettime)(int clock_id, struct timespec* tp) noexcept = nullptr;