// This file contains cross-platform init routines
#include <cstdint>
#include <cstdlib>
#include <cstring>

extern "C" {

// Linker script symbols
extern uint32_t __stack_top;
extern std::byte __data_load[];
extern std::byte __data_start[];
extern std::byte __data_end[];
extern std::byte __bss_start[];
extern std::byte __bss_end[];

using init_fn = void (*)(int, char**, char**);
extern init_fn __preinit_array_start[];
extern init_fn __preinit_array_end[];
extern init_fn __init_array_start[];
extern init_fn __init_array_end[];

extern std::byte __tdata_load[];
extern std::byte __tdata_start[];
extern std::byte __tdata_end[];
extern std::byte __tbss_start[];
extern std::byte __tbss_end[];

extern std::byte __heap_start[];
extern std::byte __heap_end[];

extern std::byte __tcb_start[];
extern std::byte __tcb_end[];

int main(int, char const* const*, char**);

[[noreturn, gnu::used, gnu::no_stack_protector, gnu::no_sanitize("all")]] void
__crt_init(uintptr_t* rsp) noexcept {
    int const argc    = static_cast<int>(rsp[0]);
    char** const argv = reinterpret_cast<char**>(&rsp[1]);
    char** const envp = reinterpret_cast<char**>(&rsp[1 + argc + 1]);

    // TODO disable stack protector here too?
    if (+__data_start != +__data_load)
        std::memcpy(__data_start, __data_load, __data_end - __data_start);
    std::memset(__bss_start, 0, __bss_end - __bss_start);

    // TODO how do we set up the thread control block? tdata and tbss should be allocated for each
    // thread
    __init_tls();
    environ        = envp;
    __orig_environ = envp;

    __std_init_heap(__heap_start, __heap_end - __heap_start);

    for (auto x = __preinit_array_start; x != __preinit_array_end; ++x) { (*x)(argc, argv, envp); }
    for (auto x = __init_array_start; x != __init_array_end; ++x) { (*x)(argc, argv, envp); }

    int r = main(argc, argv, envp);

    std::exit(r);
}
}
