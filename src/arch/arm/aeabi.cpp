#include <bit>
#include <cstdint>
#include <cstring>

extern "C" {

struct __div_result {
    uint64_t quot;
    uint64_t rem;
};

[[gnu::pcs("aapcs"), gnu::naked, gnu::noinline]] static void
__value_in_regs(uint64_t a, uint64_t b) noexcept {
    asm("bx lr");
}
[[gnu::pcs("aapcs"), gnu::naked, gnu::noinline]] static void
__value_in_regs(int64_t a, int64_t b) noexcept {
    asm("bx lr");
}

static inline uint32_t div2by1_normalized(uint32_t u1, uint32_t u0, uint32_t v) {
    uint32_t v1 = v >> 16;
    uint32_t v0 = v & 0xFFFF;

    // Digit 1 (high 16 bits of quotient)
    uint32_t q1 = u1 / v1;
    uint32_t r1 = u1 % v1;
    while (q1 >= 0x10000 || (uint64_t)q1 * v0 > (((uint64_t)r1 << 16) | (u0 >> 16))) {
        q1--;
        r1 += v1;
        if (r1 >= 0x10000) break;
    }

    // Digit 0 (low 16 bits of quotient)
    uint32_t rem_mid = (((uint64_t)u1 << 16) | (u0 >> 16)) - (uint64_t)q1 * v;
    uint32_t q0      = rem_mid / v1;
    uint32_t r0      = rem_mid % v1;
    while (q0 >= 0x10000 || (uint64_t)q0 * v0 > (((uint64_t)r0 << 16) | (u0 & 0xFFFF))) {
        q0--;
        r0 += v1;
        if (r0 >= 0x10000) break;
    }

    return (q1 << 16) | q0;
}

// Return void to not have to deal with hidden pointers and other abi shenanigans.
// This declaration is never visible to user code anyway, only the compiler emits calls.
[[gnu::pcs("aapcs")]] void __aeabi_uldivmod(uint64_t n, uint64_t d) {

    // Fast-path: Dividend < Divisor
    if (n < d) { [[clang::musttail]] return __value_in_regs(0, n); }

    uint32_t d1 = (uint32_t)(d >> 32);
    uint32_t d0 = (uint32_t)d;
    uint32_t n1 = (uint32_t)(n >> 32);
    uint32_t n0 = (uint32_t)n;

    if (d1 == 0 && n1 == 0) {
        [[clang::musttail]] return __value_in_regs(uint64_t(n0 / d0), uint64_t(n0 % d0));
    }

    // -------------------------------------------------------------
    // Branch 1: Divisor has high 32 bits set (d1 != 0)
    // Quotient is guaranteed to be 32 bits (quot >> 32 == 0)
    // -------------------------------------------------------------
    if (d1 != 0) {
        int s = __builtin_clz(d1);
        uint32_t q;

        if (s == 0) {
            // d1 has bit 31 set: estimate quotient using n1 / d1
            q = n1 / d1;
        } else {
            // Normalize so divisor MSB is bit 31
            uint64_t d_norm = d << s;
            uint64_t n_norm = n << s;
            uint32_t v1     = (uint32_t)(d_norm >> 32);
            uint32_t u2     = (uint32_t)(n >> (64 - s));
            uint32_t u1     = (uint32_t)(n_norm >> 32);

            // Estimate q using normalized upper words
            if (u2 >= v1) {
                q = 0xFFFFFFFF;
            } else {
                q = div2by1_normalized(u2, u1, v1);
            }
        }

        // Multiply and adjust (at most 1-2 corrections)
        uint64_t prod = (uint64_t)q * d;
        while (n < prod) {
            q--;
            prod -= d;
        }

        [[clang::musttail]] return __value_in_regs(q, n - prod);
    }

    // -------------------------------------------------------------
    // Branch 2: Divisor is strictly 32 bits (d1 == 0)
    // -------------------------------------------------------------
    uint32_t q1 = n1 / d0;
    uint32_t r1 = n1 % d0;

    uint32_t q0;
    if (r1 == 0) {
        // Pure 32/32 divide
        q0 = n0 / d0;
    } else {
        // [r1 : n0] / d0 using normalized radix-2^16
        int s       = __builtin_clz(d0);
        uint32_t v  = d0 << s;
        uint32_t u1 = (r1 << s) | (n0 >> (32 - s));
        uint32_t u0 = n0 << s;
        q0          = div2by1_normalized(u1, u0, v);
    }

    // Exact remainder from 64-bit multiply
    uint64_t q_full = ((uint64_t)q1 << 32) | q0;
    uint64_t prod   = q_full * d0;
    while (n < prod) {
        q_full--;
        prod -= d0;
    }

    [[clang::musttail]] return __value_in_regs(q_full, n - prod);
}
[[gnu::pcs("aapcs")]] void __aeabi_ldivmod(int64_t a, int64_t b) noexcept {
    // ARM RTABI / hardware wrapping edge case:
    // INT64_MIN / -1 overflows 64-bit signed representation.
    if (a == INT64_MIN && b == -1) { [[clang::musttail]] return __value_in_regs(INT64_MIN, 0); }

    bool const neg_quot = (a < 0) ^ (b < 0);
    bool const neg_rem  = (a < 0);

    // Cast before negation to avoid signed overflow UB on INT64_MIN
    uint64_t const ua = (a < 0) ? -static_cast<uint64_t>(a) : static_cast<uint64_t>(a);
    uint64_t const ub = (b < 0) ? -static_cast<uint64_t>(b) : static_cast<uint64_t>(b);

    // DAG combining lowers these adjacent operations into a single ISD::UDIVREM,
    // emitting exactly one call to __aeabi_uldivmod.
    uint64_t const uq = ua / ub;
    uint64_t const ur = ua % ub;

    uint64_t const q = neg_quot ? -uq : uq;
    uint64_t const r = neg_rem ? -ur : ur;

    [[clang::musttail]] return __value_in_regs(int64_t(q), int64_t(r));
}

/**
 * Logical Shift Left: uint64_t << int
 * Inputs:  {r0, r1} = 64-bit value (r0: low, r1: high), r2 = shift count
 * Returns: {r0, r1} = shifted 64-bit value
 */
[[gnu::naked]] uint64_t __aeabi_llsl(uint64_t val, int shift) noexcept {
    asm volatile(R"(
        cmp     r2, #32
        bhs     1f

        /* Shift < 32 */
        lsls    r1, r1, r2
        rsbs    r3, r2, #32        /* r3 = 32 - shift */
        lsrs    r3, r0, r3        /* r3 = low >> (32 - shift) */
        orrs    r1, r1, r3        /* r1 |= r3 */
        lsls    r0, r0, r2        /* r0 = low << shift */
        bx      lr

    1:
        /* 32 <= Shift < 64 */
        cmp     r2, #64
        bhs     2f
        subs    r2, r2, #32
        lsls    r1, r0, r2
        movs    r0, #0
        bx      lr

    2:
        /* Shift >= 64 */
        movs    r0, #0
        movs    r1, #0
        bx      lr
    )");
}

/**
 * Logical Shift Right (Zero-fill): uint64_t >> int
 * Inputs:  {r0, r1} = 64-bit value (r0: low, r1: high), r2 = shift count
 * Returns: {r0, r1} = shifted 64-bit value
 */
[[gnu::naked]] uint64_t __aeabi_llsr(uint64_t val, int shift) noexcept {
    asm volatile(R"(
        cmp     r2, #32
        bhs     1f

        /* Shift < 32 */
        lsrs    r0, r0, r2
        rsbs    r3, r2, #32        /* r3 = 32 - shift */
        lsls    r3, r1, r3        /* r3 = high << (32 - shift) */
        orrs    r0, r0, r3        /* r0 |= r3 */
        lsrs    r1, r1, r2        /* r1 = high >> shift */
        bx      lr

    1:
        /* 32 <= Shift < 64 */
        cmp     r2, #64
        bhs     2f
        subs    r2, r2, #32
        lsrs    r0, r1, r2
        movs    r1, #0
        bx      lr

    2:
        /* Shift >= 64 */
        movs    r0, #0
        movs    r1, #0
        bx      lr
    )");
}

/**
 * Arithmetic Shift Right (Sign-extending): int64_t >> int
 * Inputs:  {r0, r1} = 64-bit signed value (r0: low, r1: high), r2 = shift count
 * Returns: {r0, r1} = shifted 64-bit value
 */
[[gnu::naked]] int64_t __aeabi_lasr(int64_t val, int shift) noexcept {
    asm volatile(R"(
        cmp     r2, #32
        bhs     1f

        /* Shift < 32 */
        lsrs    r0, r0, r2
        rsbs    r3, r2, #32        /* r3 = 32 - shift */
        lsls    r3, r1, r3        /* r3 = high << (32 - shift) */
        orrs    r0, r0, r3
        asrs    r1, r1, r2        /* r1 = high asr shift (sign preserved) */
        bx      lr

    1:
        /* 32 <= Shift < 64 */
        cmp     r2, #64
        bhs     2f
        subs    r2, r2, #32
        asrs    r0, r1, r2
        asrs    r1, r1, #31       /* fill r1 with the sign bit */
        bx      lr

    2:
        /* Shift >= 64 */
        asrs    r1, r1, #31       /* fill high with sign bit */
        mov     r0, r1            /* low = high */
        bx      lr
    )");
}

void __aeabi_memcpy(void* dest, void const* src, size_t n) {
    memcpy(dest, src, n);
}
void __aeabi_memcpy4(void* dest, void const* src, size_t n) {
    memcpy(dest, src, n);
}
void __aeabi_memcpy8(void* dest, void const* src, size_t n) {
    memcpy(dest, src, n);
}

void __aeabi_memmove(void* dest, void const* src, size_t n) {
    memmove(dest, src, n);
}
void __aeabi_memmove4(void* dest, void const* src, size_t n) {
    memmove(dest, src, n);
}
void __aeabi_memmove8(void* dest, void const* src, size_t n) {
    memmove(dest, src, n);
}

// Note the reversed order of 'n' and 'c'
void __aeabi_memset(void* dest, size_t n, int c) {
    memset(dest, c, n);
}
void __aeabi_memset4(void* dest, size_t n, int c) {
    memset(dest, c, n);
}
void __aeabi_memset8(void* dest, size_t n, int c) {
    memset(dest, c, n);
}

void __aeabi_memclr(void* dest, size_t n) {
    memset(dest, 0, n);
}
void __aeabi_memclr4(void* dest, size_t n) {
    memset(dest, 0, n);
}
void __aeabi_memclr8(void* dest, size_t n) {
    memset(dest, 0, n);
}

}
