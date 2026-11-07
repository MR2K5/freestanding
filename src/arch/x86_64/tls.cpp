#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

extern "C" {

using std::byte;
extern byte __tdata_start[];
extern byte __tdata_end[];
extern byte __tdata_load[];
extern byte __tbss_start[];
extern byte __tbss_end[];
extern byte __tcb_start[];

struct x86_64_tcb {
    void* self;           // %fs:0x00 - MUST point to self
    void* dtv = nullptr;  // %fs:0x08 - Dynamic Thread Vector (nullptr for static)
    void* prev;           // %fs:0x10
    void* next;           // %fs:0x18
    uintptr_t sysinfo;    // %fs:0x20
    uintptr_t stack_guard = 0x595a5a5a5a5a5a5aull;  // %fs:0x28 - Stack canary for -fstack-protector
};

void __set_tls_addr(void* p) noexcept {
    asm("wrfsbase %0\n\t"
        "mov %0, (%0)"
        :
        : "r"(p)
        : "memory");
}

void* __get_tls_addr() noexcept {
    void* ret;
    asm volatile("rdfsbase %0" : "=r"(ret)::"memory");
    return ret;
}



void __init_tls() noexcept {
    memset(__tbss_start, 0, __tbss_end - __tbss_start);
    auto* tcb = reinterpret_cast<x86_64_tcb*>(__tcb_start);
    tcb->self = tcb;
    tcb->dtv = nullptr;
    tcb->stack_guard = 0x595a5a5a5a5a5a5aULL;
    __set_tls_addr(tcb);
}

}
