
#include <cstdint>

extern "C" [[gnu::naked, noreturn]] void _start() noexcept {
    asm(R"(
        .cfi_undefined %rip
        cld
        xor %ebp, %ebp
        
        mov %rsp, %rdi

        and $-16, %rsp
        .cfi_def_cfa_register %rsp
        .cfi_def_cfa_offset 0

        call __crt_init
    )");
}
