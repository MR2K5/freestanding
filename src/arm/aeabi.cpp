#include <bit>
#include <cstdint>

extern "C" {

struct __div_result {
    uint64_t quot;
    uint64_t rem;
};

[[gnu::pcs("aapcs"), gnu::naked, gnu::noinline]] static void __value_in_regs(uint64_t a, uint64_t b) noexcept {
    asm("bx lr");
}
[[gnu::pcs("aapcs"), gnu::naked, gnu::noinline]] static void __value_in_regs(int64_t a, int64_t b) noexcept {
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

    if (d1 == 0 && n1 == 0) { [[clang::musttail]] return __value_in_regs(uint64_t(n0 / d0), uint64_t(n0 % d0)); }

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
    if (a == INT64_MIN && b == -1) {
        [[clang::musttail]] return __value_in_regs(INT64_MIN, 0);
    }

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
    uint64_t const r = neg_rem  ? -ur : ur;

    [[clang::musttail]] return __value_in_regs(int64_t(q), int64_t(r));
}



}
