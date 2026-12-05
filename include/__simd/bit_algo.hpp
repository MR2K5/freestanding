#pragma once

#include <__simd/core.hpp>
#include <__simd/vec.hpp>
#include <bit>
#include <concepts>
#include <type_traits>

namespace std::simd {

inline namespace __algo {

template<class V>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> __simd_to_signed(V x) {
    using T = V::value_type;
    return rebind_t<make_signed_t<T>, V>(x);
}

template<class T, size_t N> constexpr auto __simd_to_signed(T [[clang::ext_vector_type(N)]] x) {
    return vec<make_signed_t<T>, N>(vec<T, N>(x));
}

template<__simd_vec_type V> requires integral<typename V::value_type>
constexpr V byteswap(V const& v) noexcept {
    using T    = V::value_type;
    auto bytes = std::bit_cast<vec<char, V::size() * sizeof(T)>>(v);
    auto rev   = permute(bytes, [](__simd_size_type i) { return i ^ (sizeof(T) - 1); });
    return std::bit_cast<V>(rev);
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_reverse(V const& v) noexcept {
    return V(__builtin_elementwise_bitreverse(v.__store()));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> bit_width(V const& v) noexcept {
    return (make_signed_t<typename V::value_type>)__bit_width<typename V::value_type>()
         - countl_zero(v);
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> countl_zero(V const& v) noexcept {
    return __simd_to_signed(
        __builtin_elementwise_clzg(v.__store(), V(__bit_width<typename V::value_type>()).__store())
    );
}
template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> countl_one(V const& v) noexcept {
    return countl_zero(~v);
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> countr_zero(V const& v) noexcept {
    return __simd_to_signed(
        __builtin_elementwise_ctzg(v.__store(), V(__bit_width<typename V::value_type>()).__store())
    );
}
template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> countr_one(V const& v) noexcept {
    return countr_zero(~v);
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr rebind_t<make_signed_t<typename V::value_type>, V> popcount(V const& v) noexcept {
    return __simd_to_signed(__builtin_elementwise_popcount(v.__store()));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_floor(V const& v) noexcept {
    using T       = typename V::value_type;
    constexpr T W = sizeof(T) * 8;
    // For v == 0, shift wraps to W - 1; masking (v != 0) zeroes the result without a select
    V non_zero = V(v != V(0)) & V(1);
    V shift    = (V(W - 1) - countl_zero(v)) & V(W - 1);
    return non_zero << shift;
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_ceil(V const& v) noexcept {
    using T       = typename V::value_type;
    constexpr T W = sizeof(T) * 8;
    V shift       = (V(0) - countl_zero(v - V(1))) & V(W - 1);
    return V(1) << shift;
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr typename V::mask_type has_single_bit(V const& v) noexcept {
    return popcount(v) == __simd_to_signed(V(cw<1>));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V rotl(V const& v, V const& s) noexcept {
#if __has_builtin(__builtin_elementwise_rotl)
    return V(__builtin_elementwise_rotl(v.__store(), s.__store()));
#else
    using T          = typename V::value_type;
    constexpr T mask = sizeof(T) * 8 - 1;
    V u              = s & V(T(mask));
    V inv            = (V(T(0)) - u) & V(T(mask));
    return (v << u) | (v >> inv);
#endif
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V rotr(V const& v, V const& s) noexcept {
#if __has_builtin(__builtin_elementwise_rotr)
    return V(__builtin_elementwise_rotr(v.__store(), s.__store()));
#else
    using T          = typename V::value_type;
    constexpr T mask = sizeof(T) * 8 - 1;
    V u              = s & V(T(mask));
    V inv            = (V(T(0)) - u) & V(T(mask));
    return (v >> u) | (v << inv);
#endif
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V rotl(V const& v, int s) noexcept {
    using T              = typename V::value_type;
    constexpr unsigned W = sizeof(T) * 8;
    unsigned u           = static_cast<unsigned>(s) & (W - 1);
    if (u == 0) return v;
#if __has_builtin(__builtin_elementwise_rotl)
    return V(__builtin_elementwise_rotl(v.__store(), V(T(u)).__store()));
#else
    return (v << static_cast<__simd_size_type>(u)) | (v >> static_cast<__simd_size_type>(W - u));
#endif
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V rotr(V const& v, int s) noexcept {
    using T              = typename V::value_type;
    constexpr unsigned W = sizeof(T) * 8;
    unsigned u           = static_cast<unsigned>(s) & (W - 1);
    if (u == 0) return v;
#if __has_builtin(__builtin_elementwise_rotr)
    return V(__builtin_elementwise_rotr(v.__store(), V(T(u)).__store()));
#else
    return (v >> static_cast<__simd_size_type>(u)) | (v << static_cast<__simd_size_type>(W - u));
#endif
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_compress(V const& v, V const& mask) noexcept {
    return V(__builtin_elementwise_pext(v.__store(), mask.__store()));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_expand(V const& v, V const& mask) noexcept {
    return V(__builtin_elementwise_pdep(v.__store(), mask.__store()));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_compress(V const& v, typename V::value_type m) noexcept {
    return V(__builtin_elementwise_pext(v.__store(), V(m).__store()));
}

template<__simd_vec_type V> requires unsigned_integral<typename V::value_type>
constexpr V bit_expand(V const& v, typename V::value_type m) noexcept {
    return V(__builtin_elementwise_pdep(v.__store(), V(m).__store()));
}

template<__simd_integral VX, __simd_integral VS>
requires(VX::size() == VS::size())
     && (sizeof(typename VX::value_type) == sizeof(typename VS::value_type))
constexpr VX shl(const VX& x, const VS& s) noexcept {
    using TX       = typename VX::value_type;
    using UX       = make_unsigned_t<TX>;
    using US       = make_unsigned_t<typename VS::value_type>;
    using UVX      = rebind_t<UX, VX>;
    using UVS      = rebind_t<US, VS>;
    constexpr UX W = sizeof(TX) * 8;

    auto ux      = static_cast<UVX>(x);
    auto us      = static_cast<UVS>(s);
    auto mask    = us < UVS(cw<W>);
    auto shifted = ux << static_cast<UVX>(us & UVS(cw<W - 1>));
    return static_cast<VX>(select(mask, shifted, UVX(cw<0>)));
}

template<__simd_integral VX, __simd_integral VS>
requires(VX::size() == VS::size())
     && (sizeof(typename VX::value_type) == sizeof(typename VS::value_type))
constexpr VX shr(const VX& x, const VS& s) noexcept {
    using TX       = typename VX::value_type;
    using UX       = make_unsigned_t<TX>;
    using US       = make_unsigned_t<typename VS::value_type>;
    using UVS      = rebind_t<US, VS>;
    constexpr UX W = sizeof(TX) * 8;

    auto us   = static_cast<UVS>(s);
    auto mask = us < UVS(cw<W>);

    if constexpr (is_signed_v<TX>) {
        auto clamped = select(mask, us, UVS(cw<W - 1>));
        return x >> static_cast<VX>(clamped);
    } else {
        auto shifted = x >> static_cast<VX>(us & UVS(cw<W - 1>));
        return select(mask, shifted, VX(cw<0>));
    }
}

template<__simd_integral V, integral S> constexpr V shl(V const& x, S s) noexcept {
    using TX             = typename V::value_type;
    using UX             = make_unsigned_t<TX>;
    using UV             = rebind_t<UX, V>;
    constexpr unsigned W = sizeof(TX) * 8;

    auto us = static_cast<make_unsigned_t<S>>(s);
    if (us >= W) return V(cw<0>);
    return static_cast<V>(static_cast<UV>(x) << static_cast<__simd_size_type>(us));
}

template<__simd_integral V, integral S> constexpr V shr(V const& x, S s) noexcept {
    using TX             = typename V::value_type;
    constexpr unsigned W = sizeof(TX) * 8;

    auto us = static_cast<make_unsigned_t<S>>(s);
    if (us >= W) {
        if constexpr (is_signed_v<TX>) {
            return x >> static_cast<__simd_size_type>(W - 1);
        } else {
            return V(cw<0>);
        }
    }
    return x >> static_cast<__simd_size_type>(us);
}

}  // namespace __algo
}  // namespace std::simd
