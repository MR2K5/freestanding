
extern "C" [[gnu::naked, noreturn]] void _start() noexcept {
    asm(R"(
        .cfi_undefined %rip
        cld
        xor %ebp, %ebp
        
        mov (%rsp), %rdi
        lea 8(%rsp), %rsi
        lea 8(%rsp, %rdi, 8), %rdx

        and $-16, %rsp
        .cfi_def_cfa_register %rsp
        .cfi_def_cfa_offset 0

        call __crt_init
    )");
}
