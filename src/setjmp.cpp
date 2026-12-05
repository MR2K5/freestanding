
#include "emergency_allocate.hpp"
#include "unwind.h"
#include <csetjmp>
#include <cstdint>
#include <cstdlib>
#include <cxxabi.h>
#include <exception>

[[gnu::naked]] int setjmp(jmp_buf env) noexcept {
    asm(R"(
        mov %rbx, (%rdi)
        mov %rbp, 8(%rdi)
        mov %r12, 16(%rdi)
        mov %r13, 24(%rdi)
        mov %r14, 32(%rdi)
        mov %r15, 40(%rdi)
        
        lea 8(%rsp), %rax
        mov %rax, 48(%rdi) # rsp as in caller
        mov (%rsp), %rax
        mov %rax, 56(%rdi) # rip as in caller

        xor %eax, %eax
        ret
    )");
}

[[gnu::naked, noreturn]] static void __longjmp_install(jmp_buf env, int val) noexcept {
    asm(R"(
        mov %esi, %eax
        test %eax, %eax
        jnz 1f
        mov $1, %eax

    1:
        mov (%rdi), %rbx
        mov 8(%rdi), %rbp
        mov 16(%rdi), %r12
        mov 24(%rdi), %r13
        mov 32(%rdi), %r14
        mov 40(%rdi), %r15
        mov 48(%rdi), %rsp
        jmp *56(%rdi)
    )");
}

struct __longjmp_exc: _Unwind_Exception {
    uint64_t* env;
    int val;
};

static constexpr char __longjmp_class[8] = "LONGJMP";

static _Unwind_Reason_Code __longjmp_stop_fn(
    int version, _Unwind_Action, uint64_t exceptionClass,
    _Unwind_Exception* exceptionObject, _Unwind_Context* context, void*
) {
    if (version != 1) return _URC_FATAL_PHASE2_ERROR;
    if (exceptionClass != std::bit_cast<uint64_t>(__longjmp_class)) return _URC_FATAL_PHASE2_ERROR;

    auto self = static_cast<__longjmp_exc*>(exceptionObject);

    auto cfa = _Unwind_GetCFA(context);
    if (cfa == 0) return _URC_END_OF_STACK;
    if (cfa > self->env[6]) {
        auto env = self->env;
        auto val = self->val;
        _Unwind_DeleteException(self);
        __longjmp_install(env, val);
    }

    return _URC_NO_REASON;
}

static void __longjmp_cleanup(_Unwind_Reason_Code, _Unwind_Exception* ex) noexcept {
    std::free_with_emergency_fallback(static_cast<__longjmp_exc*>(ex));
}

void longjmp(uint64_t* env, int val) {
    auto p =
        static_cast<__longjmp_exc*>(std::__allocate_with_emergency_fallback(sizeof(__longjmp_exc)));
    if (!p) std::abort();

    p->exception_class   = std::bit_cast<uint64_t>(__longjmp_class);
    p->exception_cleanup = &__longjmp_cleanup;
    p->env               = env;
    p->val               = val;

    _Unwind_ForcedUnwind(p, __longjmp_stop_fn, nullptr);
}
