#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <debugging>
#include <platform.hpp>
#include <utility>

#include "interface.hpp"

intptr_t syscall_impl(
    intptr_t id, intptr_t n0, intptr_t n1, intptr_t n2, intptr_t n3, intptr_t n4, intptr_t n5
) noexcept {
#ifdef __x86_64__
    register intptr_t rax asm("rax") = id;
    register intptr_t r0 asm("rdi")  = n0;
    register intptr_t r1 asm("rsi")  = n1;
    register intptr_t r2 asm("rdx")  = n2;
    register intptr_t r3 asm("r10")  = n3;
    register intptr_t r4 asm("r8")   = n4;
    register intptr_t r5 asm("r9")   = n5;
    asm volatile(R"(
    syscall
)"
                 : "+r"(rax)
                 : "r"(r0), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5)
                 : "memory", "r11", "rcx");
    return rax;
#elifdef __arch64__
#  error
#elifdef __riscv
#  error
#elifdef __arm__
    register intptr_t r7 asm("r8") = id;
    register intptr_t r0 asm("r0") = n0;
    register intptr_t r1 asm("r1") = n1;
    register intptr_t r2 asm("r2") = n2;
    register intptr_t r3 asm("r3") = n3;
    register intptr_t r4 asm("r4") = n4;
    register intptr_t r5 asm("r5") = n5;
    asm volatile(R"(
        mov r6, r7
        mov r7, r8
        svc %[imm]
        mov r7, r6)"
                 : "+r"(r0)
                 : [imm] "i"(0), "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5)
                 : "memory", "r6");
    return r0;
#elifdef __i386__
#  error
#endif
}

bool std::is_debugger_present() noexcept {
    return false;
}

extern "C" void __debug_print(char const* s) noexcept {
    syscall(Syscall::write, 1, s, std::strlen(s));
}

extern "C" void __debug_print_n(char const* s, size_t len) noexcept {
    syscall(Syscall::write, 1, s, len);
}

void _Exit(int r) noexcept {
    syscall(Syscall::exit_group, r);
    std::unreachable();
}

namespace std::chrono {
    
auto steady_clock::now() noexcept -> time_point {
    timespec ts;
    __vdso_clock_gettime(CLOCK_MONOTONIC, &ts);
    return time_point(seconds(ts.tv_sec) + nanoseconds(ts.tv_nsec));
}

}  // namespace std::chrono
