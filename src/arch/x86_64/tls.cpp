#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>

extern "C" {

using std::byte;
extern byte __tdata_start[];
extern byte __tdata_end[];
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

static_assert(offsetof(x86_64_tcb, stack_guard) == 0x28);

[[gnu::no_stack_protector]] void __set_tls_addr(void* p) noexcept {
    asm("wrfsbase %0\n\t" : : "r"(p) : "memory");
}

[[gnu::no_stack_protector]] void* __get_tls_addr() noexcept {
    void* ret;
    asm volatile("rdfsbase %0" : "=r"(ret)::"memory");
    return ret;
}

alignas(16) constinit inline static byte primary_thread_area[16 * 4096];

[[gnu::no_stack_protector, gnu::no_sanitize("all")]] void __init_tls() noexcept {
    uintptr_t tdata_size =
        reinterpret_cast<uintptr_t>(__tdata_end) - reinterpret_cast<uintptr_t>(__tdata_start);
    uintptr_t tbss_size =
        reinterpret_cast<uintptr_t>(__tbss_end) - reinterpret_cast<uintptr_t>(__tbss_start);

    // Maximum TLS alignment requirement (typically 16 or 64)
    constexpr size_t tls_align = 64;

    // Size of the TLS data image padded to the alignment boundary
    uintptr_t tls_memsz = tdata_size + tbss_size;
    uintptr_t tls_bytes = (tls_memsz + (tls_align - 1)) & ~(tls_align - 1);

    // Buffer verification: Ensure our buffer is large enough
    assert(tls_bytes + sizeof(x86_64_tcb) <= sizeof(primary_thread_area));

    // 2. Populate the TLS template in the static buffer
    byte* tls_base = primary_thread_area;
    if (tdata_size > 0) { memcpy(tls_base, __tdata_start, tdata_size); }
    if (tbss_size > 0) { memset(tls_base + tdata_size, 0, tbss_size); }

    // 3. Position the TCB immediately at tls_bytes
    // FS_BASE must point directly to the TCB struct
    auto* tcb        = reinterpret_cast<x86_64_tcb*>(tls_base + tls_bytes);
    tcb->self        = tcb;
    tcb->dtv         = nullptr;
    tcb->stack_guard = 0x595a5a5a5a5a5a5aULL;

    // 4. Set FS_BASE
    asm volatile("wrfsbase %0" : : "r"(tcb) : "memory");
}
}
