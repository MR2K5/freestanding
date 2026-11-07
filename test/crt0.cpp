
#include <cstddef>


extern "C" [[noreturn, gnu::naked]] void _start() noexcept {
    asm(R"(
        mov r0, sp
        bic r0, r0, #7
        mov sp, r0
        mov r0, #0
        mov lr, r0
        b __crt_init
    )");
}