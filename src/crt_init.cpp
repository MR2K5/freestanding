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

extern void (*__init_array_start[])();
extern void (*__init_array_end[])();

extern std::byte __tdata_load[];
extern std::byte __tdata_start[];
extern std::byte __tdata_end[];
extern std::byte __tbss_start[];
extern std::byte __tbss_end[];

extern std::byte __heap_start[];
extern std::byte __heap_end[];

int main();

[[noreturn, gnu::used]] void __crt_init() noexcept {
    if (+__data_start != +__data_load)
        std::memcpy(__data_start, __data_load, __data_end - __data_start);
    std::memset(__bss_start, 0, __bss_end - __bss_start);

    std::memcpy(__tdata_start, __tdata_load, __tdata_end - __tdata_start);
    std::memset(__tbss_start, 0, __tbss_end - __tbss_start);

    __std_init_heap(__heap_start, __heap_end - __heap_start);

    for (auto x = __init_array_start; x != __init_array_end; ++x) { (*x)(); }

    int r = main();

    std::exit(r);
}
}
