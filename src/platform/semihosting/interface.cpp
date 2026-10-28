#include <cstdint>
#include <debugging>
#include <platform.hpp>

bool std::is_debugger_present() noexcept {
    return false;
}

extern "C" void __debug_print(char const* s) noexcept {
    register auto r0 asm("r0") = 0x04;
    register auto r1 asm("r1") = s;
    asm volatile("bkpt 0xAB" : : "r"(r0), "r"(r1));
}

extern "C" void __debug_print_n(char const* s,  size_t n) noexcept {
    for (size_t i = 0; i < n; ++i) {
        register uintptr_t r0 asm("r0") = 0x03; // SYS_WRITEC
        register uintptr_t r1 asm("r1") = reinterpret_cast<uintptr_t>(&s[i]);
        asm volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
    }
}

void _Exit(int r) noexcept {
    uint32_t params[2] = {
        0x20026,                  // ADP_Stopped_ApplicationExit
        static_cast<uint32_t>(r)  // Return code for host shell ($?)
    };
    register uint32_t r0 asm("r0")  = 0x20;
    register uint32_t* r1 asm("r1") = params;
    asm volatile("bkpt 0xAB" : : "r"(r0), "r"(r1));
    while (1);
}
