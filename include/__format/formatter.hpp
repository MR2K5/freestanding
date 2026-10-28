#pragma once

#include <__algorithm/mutating.hpp>
#include <__format/core.hpp>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace std {

enum class align_dir : unsigned char { none, before, center, after };
enum class sign_opt : unsigned char { none, plus, minus, space };

template<typename C> struct __std_format_spec {
    static constexpr int no_id   = -1;
    static constexpr int auto_id = -2;

    C fill          = static_cast<C>(' ');
    align_dir align = align_dir::none;
    sign_opt sign   = sign_opt::none;

    int width    = -1;
    int width_id = no_id;  // no_id, auto_id, or manual id >= 0
    int prec     = -1;
    int prec_id  = no_id;  // no_id, auto_id, or manual id >= 0

    char type      = 0;
    bool alternate = false;
    bool pad       = false;
    bool useloc    = false;

    struct parse_result {
        __std_format_spec spec;
        std::basic_string_view<C> rest;
    };

    // TODO should we STATICALLY_WIDEN
    constexpr auto parse(basic_format_parse_context<C>& ctx) {
        basic_string_view sv{ctx.begin(), ctx.end()};
        __std_format_spec& spec = *this;

        auto peek = [&](size_t offset = 0) -> std::optional<C> {
            if (offset < sv.size()) return sv[offset];
            return std::nullopt;
        };

        auto match_char = [&](C ch) -> bool {
            if (!sv.empty() && sv.front() == ch) {
                sv.remove_prefix(1);
                return true;
            }
            return false;
        };

        auto parse_align = [](C ch) -> align_dir {
            if (ch == static_cast<C>('<')) return align_dir::after;
            if (ch == static_cast<C>('>')) return align_dir::before;
            if (ch == static_cast<C>('^')) return align_dir::center;
            return align_dir::none;
        };

        // 1. [[fill] align]
        if (sv.size() >= 2) {
            auto a = parse_align(sv[1]);
            if (a != align_dir::none && sv[0] != static_cast<C>('{')
                && sv[0] != static_cast<C>('}')) {
                spec.fill  = sv[0];
                spec.align = a;
                sv.remove_prefix(2);
            }
        }
        if (spec.align == align_dir::none && !sv.empty()) {
            auto a = parse_align(sv[0]);
            if (a != align_dir::none) {
                spec.align = a;
                sv.remove_prefix(1);
            }
        }

        // 2. [sign]
        if (!sv.empty()) {
            if (match_char(static_cast<C>('+')))
                spec.sign = sign_opt::plus;
            else if (match_char(static_cast<C>('-')))
                spec.sign = sign_opt::minus;
            else if (match_char(static_cast<C>(' ')))
                spec.sign = sign_opt::space;
        }

        // 3. [#]
        if (match_char(static_cast<C>('#'))) { spec.alternate = true; }

        // 4. [0]
        if (match_char(static_cast<C>('0'))) { spec.pad = true; }

        // Helper: parse decimal integer or dynamic {arg-id}
        auto parse_field = [&]() {
            struct field_val {
                int value;
                int id;
            };
            if (sv.empty()) return field_val{-1, no_id};

            // Dynamic: {} or {integer}
            if (match_char(static_cast<C>('{'))) {
                if (match_char(static_cast<C>('}'))) { return field_val{0, auto_id}; }

                int id          = 0;
                bool has_digits = false;
                while (!sv.empty() && sv.front() >= static_cast<C>('0')
                       && sv.front() <= static_cast<C>('9')) {
                    has_digits = true;
                    id         = id * 10 + (sv.front() - static_cast<C>('0'));
                    sv.remove_prefix(1);
                }

                if (!has_digits || !match_char(static_cast<C>('}'))) {
                    _THROW(format_error("invalid format specifier: invalid dynamic arg-id"));
                }
                return field_val{0, id};
            }

            // Static positive integer
            if (sv.front() >= static_cast<C>('0') && sv.front() <= static_cast<C>('9')) {
                int val = 0;
                while (!sv.empty() && sv.front() >= static_cast<C>('0')
                       && sv.front() <= static_cast<C>('9')) {
                    val = val * 10 + (sv.front() - static_cast<C>('0'));
                    sv.remove_prefix(1);
                }
                return field_val{val, no_id};
            }

            return field_val{-1, no_id};
        };

        // 5. [width]
        auto [w_val, w_id] = parse_field();
        if (w_id != no_id) {
            spec.width_id = w_id;
            if (width_id == auto_id)
                this->width_id = ctx.next_arg_id();
            else
                ctx.check_arg_id(width_id);
            ctx.check_dynamic_spec_integral(spec.width_id);

        } else if (w_val >= 0)
            spec.width = w_val;

        // 6. [.precision]
        if (match_char(static_cast<C>('.'))) {
            auto [p_val, p_id] = parse_field();
            if (p_id != no_id) {
                spec.prec_id = p_id;
                if (prec_id == auto_id)
                    prec_id = ctx.next_arg_id();
                else
                    ctx.check_arg_id(prec_id);
                ctx.check_dynamic_spec_integral(spec.prec_id);

            } else if (p_val >= 0)
                spec.prec = p_val;
            else
                _THROW(std::format_error("missing precision after '.'"));
        }

        // 7. [L]
        if (match_char(static_cast<C>('L'))) { spec.useloc = true; }

        // 8. [type]
        if (!sv.empty()) {
            constexpr std::string_view valid_types = "aAbBcdeEfFgGopPsxX?";
            for (char vt: valid_types) {
                if (sv.front() == static_cast<C>(vt)) {
                    spec.type = vt;
                    sv.remove_prefix(1);
                    break;
                }
            }
        }

        if (!sv.empty() && sv.front() != C('}'))
            _THROW(format_error("std-spec: leftover characters"));

        ctx.advance_to(sv.begin());
        return sv.begin();
    }

    template<class Out>
    constexpr unsigned get_width(basic_format_context<Out, C> const& ctx) const {
        if (width_id == no_id) return width == -1 ? 0 : width;

        return ctx.arg(width_id).template visit<int>([]<class T>(T const& val) -> unsigned {
            if constexpr (!integral<T> || same_as<T, bool>)
                _THROW(format_error("arg-id matches non-integral type"));
            else if constexpr (same_as<T, monostate>)
                _THROW(format_error("arg-id out of range"));
            else {
                if (val < 0) _THROW(format_error("arg-id is negative"));
                if (!in_range<unsigned>(val)) _THROW("arg-id is too large");
                return static_cast<unsigned>(val);
            }
        });
    }
    template<class Out>
    constexpr unsigned get_precision(basic_format_context<Out, C> const& ctx) const {
        if (prec_id == no_id) return prec == -1 ? unsigned(-1) : unsigned(prec);

        return ctx.arg(prec_id).template visit<int>([]<class T>(T const& val) -> unsigned {
            if constexpr (!integral<T> || same_as<T, bool>)
                _THROW(format_error("arg-id matches non-integral type"));
            else if constexpr (same_as<T, monostate>)
                _THROW(format_error("arg-id out of range"));
            else {
                if (val <= 0) _THROW(format_error("arg-id is not positive"));
                if (!in_range<unsigned>(val)) _THROW("arg-id is too large");
                return static_cast<unsigned>(val);
            }
        });
    }
};

// Capability flags defining what a specific type allows in its format-spec
enum class spec_policy : uint16_t {
    none         = 0,
    allow_sign   = 1 << 0,  // '+', '-', ' '
    allow_alt    = 1 << 1,  // '#'
    allow_zero   = 1 << 2,  // '0'
    allow_prec   = 1 << 3,  // '.precision'
    allow_locale = 1 << 4,  // 'L'
};

constexpr spec_policy operator|(spec_policy a, spec_policy b) noexcept {
    return static_cast<spec_policy>(static_cast<uint16_t>(a) | static_cast<uint16_t>(b));
}

constexpr spec_policy operator&(spec_policy a, spec_policy b) noexcept {
    return static_cast<spec_policy>(static_cast<uint16_t>(a) & static_cast<uint16_t>(b));
}

constexpr bool has_policy(spec_policy mask, spec_policy flag) noexcept {
    return (mask & flag) != spec_policy::none;
}

// Predefined policies matching standard ISO C++ type categories
namespace spec_policies {

// Strings: only width, fill/align, precision
inline constexpr spec_policy string_policy = spec_policy::allow_prec;

// Integers: sign, #, 0, L (NO precision)
inline constexpr spec_policy integer_policy = spec_policy::allow_sign | spec_policy::allow_alt
                                            | spec_policy::allow_zero | spec_policy::allow_locale;

// Floating-point: allows everything
inline constexpr spec_policy float_policy = spec_policy::allow_sign | spec_policy::allow_alt
                                          | spec_policy::allow_zero | spec_policy::allow_prec
                                          | spec_policy::allow_locale;

// Pointers: allows none of sign, #, 0, precision, L (only width and fill/align)
inline constexpr spec_policy pointer_policy = spec_policy::none;

// Characters & Booleans (formatted as text): only width and fill/align
inline constexpr spec_policy char_policy = spec_policy::none;

}  // namespace spec_policies

// General validation function
template<typename C>
constexpr void validate_format_spec(
    __std_format_spec<C> const& spec, spec_policy policy, string_view allowed_types = {}
) {
    // 1. Sign ('+', '-', ' ')
    if (spec.sign != sign_opt::none && !has_policy(policy, spec_policy::allow_sign)) {
        _THROW(format_error("sign specifier ('+', '-', ' ') not permitted for this type"));
    }

    // 2. Alternate form ('#')
    if (spec.alternate && !has_policy(policy, spec_policy::allow_alt)) {
        _THROW(format_error("'#' (alternate form) flag not permitted for this type"));
    }

    // 3. Zero-padding ('0')
    if (spec.pad) {
        if (!has_policy(policy, spec_policy::allow_zero)) {
            _THROW(format_error("'0' (zero padding) flag not permitted for this type"));
        }
    }

    // 4. Precision ('.N' or '.{id}')
    if ((spec.prec >= 0 || spec.prec_id != spec.no_id)
        && !has_policy(policy, spec_policy::allow_prec)) {
        _THROW(format_error("precision not permitted for this type"));
    }

    // 5. Locale ('L')
    if (spec.useloc && !has_policy(policy, spec_policy::allow_locale)) {
        _THROW(format_error("'L' (locale-specific form) flag not permitted for this type"));
    }

    // 6. Presentation type
    if (spec.type != 0 && !allowed_types.empty()) {
        bool match = false;
        for (C candidate: allowed_types) {
            if (spec.type == candidate) {
                match = true;
                break;
            }
        }
        if (!match) { _THROW(format_error("invalid presentation type specifier for this type")); }
    }
}

constexpr size_t __calculate_left_align(align_dir dir, size_t width, size_t est_size) {
    assert(dir != align_dir::none);
    size_t n = width <= est_size ? 0uz : width - est_size;
    switch (dir) {
    case align_dir::before: return n;
    case align_dir::after: return 0;
    case align_dir::center: return n / 2;
    default: unreachable();
    }
}

constexpr size_t __calculate_right_align(align_dir dir, size_t width, size_t est_size) {
    assert(dir != align_dir::none);
    size_t n = width <= est_size ? 0uz : width - est_size;
    switch (dir) {
    case align_dir::before: return 0;
    case align_dir::after: return n;
    case align_dir::center: return (n + 1) / 2;
    default: unreachable();
    }
}

template<class Char> constexpr size_t __estimate_width(basic_string_view<Char> sv) noexcept {
    // TODO unicode support
    return sv.size();
}

// TODO optimize fill_n with a special function on the iterator

template<class T, class Ch, class Out>
constexpr Out __format_integer(
    __std_format_spec<Ch> const& spec, T const& t, basic_format_context<Out, Ch>& ctx
) {
    assert(spec.type != 'c');

    auto out             = ctx.out();
    char const st        = spec.type;
    bool const uppercase = st == 'B' || st == 'X';
    int const base       = (st == 'b' || st == 'B') ? 2
                         : (st == 'x' || st == 'X') ? 16
                         : st == 'o'                ? 8
                                                    : 10;
    size_t est_width     = 0;
    if (spec.alternate) {
        if (base == 2 || base == 16) est_width += 2;
        if (base == 8 && t != 0) est_width += 1;
    }

    if (t < 0 || spec.sign == sign_opt::plus || spec.sign == sign_opt::space) est_width += 1;

    char buffer[8 * sizeof(T)];  // 1 per bit
    char const* buf_end = buffer;

    make_unsigned_t<T> unsigned_t(t);
    if (t < 0) unsigned_t *= -1u;
    auto res = to_chars(buffer, buffer + std::size(buffer), unsigned_t, base);
    assert(res && "How was the buffer not big enough?");
    buf_end    = res.ptr;
    est_width += buf_end - buffer;

    if (spec.type == 'X') {
        for (auto p = buffer; p != buf_end; ++p) {
            if ('a' <= *p && *p <= 'f') *p = 'A' + (*p - 'a');
        }
    }

    bool const has_padding = spec.align == align_dir::none && spec.pad;
    // Set default align dir
    auto align              = spec.align == align_dir::none ? align_dir::before : spec.align;
    size_t const width      = spec.get_width(ctx);
    size_t const n          = width <= est_width ? 0 : width - est_width;
    size_t const left_fill  = __calculate_left_align(align, width, est_width);
    size_t const right_fill = __calculate_right_align(align, width, est_width);

    // TODO locale handling if ever implemented

    if (!has_padding && left_fill) { out = ranges::fill_n(std::move(out), left_fill, spec.fill); }
    if (t < 0)
        *out++ = static_cast<Ch>('-');
    else if (spec.sign == sign_opt::plus)
        *out++ = static_cast<Ch>('+');
    else if (spec.sign == sign_opt::space)
        *out++ = static_cast<Ch>(' ');

    if (spec.alternate) {
        if (base == 8 && t != 0)
            *out++ = Ch('0');
        else if (base == 2) {
            *out++ = Ch('0');
            *out++ = uppercase ? Ch('B') : Ch('b');
        } else if (base == 16) {
            *out++ = Ch('0');
            *out++ = uppercase ? Ch('X') : Ch('x');
        }
    }

    if (has_padding) out = ranges::fill_n(std::move(out), n, Ch('0'));

    if constexpr (same_as<Out, __fmt_iter_for<char>>) {
        *out++ = string_view(buffer, buf_end);
    } else {
        out = std::move(ranges::copy(buffer, buf_end, std::move(out)).out);
    }

    if (!has_padding && right_fill) { out = ranges::fill_n(std::move(out), right_fill, spec.fill); }

    // Don't advance, the caller does it
    return out;
}

// Escapes a single char to out
template<class Ch, class Out> constexpr size_t __escape_char(Ch ch, Ch delimeter, Out& out) {
    if (ch == delimeter) {
        *out++ = Ch('\\');
        *out++ = ch;
        return 2;
    }

    switch (ch) {
    case Ch('\t'):
        *out++ = Ch('\\');
        *out++ = Ch('\t');
        return 2;
    case Ch('\n'):
        *out++ = Ch('\\');
        *out++ = Ch('\n');
        return 2;
    case Ch('\r'):
        *out++ = Ch('\\');
        *out++ = Ch('\r');
        return 2;
    case Ch('\\'):
        *out++ = Ch('\\');
        *out++ = Ch('\\');
        return 2;
    }

    if (0x20 <= ch && ch <= 0x7E) {
        *out++ = ch;
        return 1;
    }

    // TODO unicode handling, needto use \u for something and check what needs to be escaped
    assert(ch <= 0xff);

    // Hex escape
    *out++                         = Ch('\\');
    *out++                         = Ch('x');
    static constexpr Ch const* hex = STATICALLY_WIDEN(Ch, "0123456789abcdef");
    *out++ = hex[(ch & 0xf0) >> 4];  // BUG this should print the shortest sequence
    *out++ = hex[ch & 0x0f];
    return 4;
}

template<class T, class Ch, class Out>
constexpr Out
__format_char(__std_format_spec<Ch> const& spec, T const& t, basic_format_context<Out, Ch>& ctx) {
    if (!in_range<Ch>(t)) _THROW(format_error("value not in range of char-type"));

    auto out         = ctx.out();
    Ch ch            = static_cast<Ch>(t);
    size_t chars_len = 0;

    Ch buffer[6];
    if (spec.type == '?') {
        buffer[0]              = Ch('\'');
        Ch* b                  = buffer + 1;
        chars_len              = __escape_char(ch, Ch('\''), b);
        buffer[chars_len + 1]  = Ch('\'');
        chars_len             += 2;

    } else {
        buffer[0]  = ch;
        chars_len += __estimate_width(basic_string_view<Ch>(std::addressof(ch), 1));
    }

    auto align              = spec.align == align_dir::none ? align_dir::after : spec.align;
    size_t const width      = spec.get_width(ctx);
    size_t const left_fill  = __calculate_left_align(align, width, chars_len);
    size_t const right_fill = __calculate_right_align(align, width, chars_len);

    if (left_fill) out = ranges::fill_n(std::move(out), left_fill, spec.fill);
    for (size_t i = 0; i < chars_len; ++i) *out++ = buffer[i];
    if (right_fill) out = ranges::fill_n(std::move(out), right_fill, spec.fill);

    return out;
}

template<class Ch, class Out>
constexpr Out __format_string(
    __std_format_spec<Ch> const& spec, basic_string_view<Ch> sv, basic_format_context<Out, Ch>& ctx
) {
    auto out                 = ctx.out();
    size_t chars_len         = 0;
    unsigned const precision = spec.get_precision(ctx);
    sv                       = sv.substr(0, precision);  // this too must be made unicode-aware

    // Need to pre-calculate len
    if (spec.type == '?') {
        Ch buf[6];  // TODO we could use a dummy iterator
        for (auto c: sv) {
            Ch* b      = buf;
            chars_len += __escape_char(c, Ch('"'), b);
        }
        chars_len += 2;
    } else {
        chars_len = __estimate_width(sv);
    }

    chars_len = std::max(precision, chars_len);

    auto align              = spec.align == align_dir::none ? align_dir::after : spec.align;
    size_t const width      = spec.get_width(ctx);
    size_t const left_fill  = __calculate_left_align(align, width, chars_len);
    size_t const right_fill = __calculate_right_align(align, width, chars_len);

    if (left_fill) out = ranges::fill_n(std::move(out), left_fill, spec.fill);

    if (spec.type == '?') {
        *out++ = Ch('\"');
        for (auto c: sv) __escape_char(c, Ch('"'), out);
        *out++ = Ch('\"');
    } else {
        if constexpr (same_as<Out, __fmt_iter_for<Ch>>) {
            out = sv;
        } else {
            out = std::move(ranges::copy(sv, std::move(out)).out);
        }
    }

    if (right_fill) out = ranges::fill_n(std::move(out), right_fill, spec.fill);

    return out;
}

template<class T, class Ch> requires integral<T> && (!same_as<Ch, T>)struct formatter<T, Ch> {
    __std_format_spec<Ch> spec;

    constexpr auto parse(basic_format_parse_context<Ch>& ctx) {
        auto r = spec.parse(ctx);
        if (spec.type == 0) spec.type = 'd';
        if (spec.type == 'c')
            validate_format_spec(spec, spec_policies::char_policy);
        else
            validate_format_spec(spec, spec_policies::integer_policy, "bBcdoxX");

        return r;
    }

    template<class Out>
    constexpr auto format(T const& t, basic_format_context<Out, Ch>& ctx) const {
        if (spec.type != 'c') {
            return __format_integer(spec, t, ctx);
        } else {
            return __format_char(spec, t, ctx);
        }
    }
};

template<class T, class Ch> requires(is_pointer_v<T> && is_void_v<remove_pointer_t<T>>)
                                 || is_null_pointer_v<T> struct formatter<T, Ch> {
    __std_format_spec<Ch> spec;

    constexpr auto parse(basic_format_parse_context<Ch>& ctx) {
        auto r = spec.parse(ctx);
        validate_format_spec(spec, spec_policies::pointer_policy, "pP");

        // And we want to print as hex:
        spec.type      = spec.type == 'P' ? 'X' : 'x';
        spec.alternate = true;
        return r;
    }

    template<class Out> constexpr auto format(T p, basic_format_context<Out, Ch>& ctx) const {
        if (p == nullptr) {
            return __format_integer(spec, 0u, ctx);  // For constexpr
        } else {
            return __format_integer(spec, reinterpret_cast<uintptr_t>(p), ctx);
        }
    }
};

template<class T, class Ch>
requires(same_as<T, char> && same_as<Ch, char>)
     || (same_as<Ch, wchar_t> && (same_as<T, char> || same_as<T, wchar_t>))
struct formatter<T, Ch> {
    __std_format_spec<Ch> spec;

    constexpr auto parse(basic_format_parse_context<Ch>& ctx) {
        auto r = spec.parse(ctx);
        if (spec.type == 0 || spec.type == 'c' || spec.type == '?') {
            validate_format_spec(spec, spec_policies::char_policy);
        } else {
            validate_format_spec(spec, spec_policies::integer_policy, "bBdoxX");
        }
        if (spec.type == 0) spec.type = 'c';
        return r;
    }

    template<class Out> constexpr auto format(T t, basic_format_context<Out, Ch>& ctx) const {
        if (spec.type == 'c' || spec.type == '?')
            return __format_char(spec, t, ctx);
        else
            return __format_integer(spec, t, ctx);
    }

    constexpr void set_debug_format() noexcept { spec.type = '?'; }
};

template<class Ch> struct formatter<bool, Ch> {
    __std_format_spec<Ch> spec;

    constexpr auto parse(basic_format_parse_context<Ch>& ctx) {
        auto r = spec.parse(ctx);
        if (spec.type == 0) spec.type = 's';
        if (spec.type == 's')
            validate_format_spec(spec, spec_policies::char_policy);  // char_policy is the same
        else
            validate_format_spec(spec, spec_policies::integer_policy, "bBodxX");
        return r;
    }

    template<class Out> constexpr auto format(bool b, basic_format_context<Out, Ch>& ctx) const {
        if (spec.type == 's') {
            return __format_string(
                spec,
                basic_string_view<Ch>(
                    b ? STATICALLY_WIDEN(Ch, "true") : STATICALLY_WIDEN(Ch, "false")
                ),
                ctx
            );
        } else {
            return __format_integer(spec, static_cast<unsigned char>(b), ctx);
        }
    }
};

template<class T, class Ch>
requires same_as<T, Ch*> || same_as<T, Ch const*>
      || (is_bounded_array_v<T> && same_as<remove_extent_t<T>, Ch>)
      || ((__is_specialization_of_v<basic_string, T>
           || __is_specialization_of_v<basic_string_view, T>)
          && same_as<typename T::value_type, Ch>)struct formatter<T, Ch> {
    __std_format_spec<Ch> spec;

    constexpr auto parse(basic_format_parse_context<Ch>& ctx) {
        auto r = spec.parse(ctx);
        if (spec.type == 0) spec.type == 's';
        validate_format_spec(spec, spec_policies::string_policy, "s?");
        return r;
    }

    template<class Out>
    constexpr auto format(T const& t, basic_format_context<Out, Ch>& ctx) const {
        return __format_string(spec, basic_string_view<Ch>(t), ctx);
    }

    constexpr void set_debug_format() noexcept { spec.type = '?'; }
};

template<class T, class Char> requires floating_point<T> struct formatter<T, Char> {
    __std_format_spec<Char> spec;

    constexpr auto parse(basic_format_parse_context<Char>& ctx) {
        assert(false);
        auto r = spec.parse(ctx);
        // validate_format_spec(spec, spec_policies::string_policy, "s?");
        return r;
    }

    template<class Out>
    constexpr Out format(T const& t, basic_format_context<Out, Char>& ctx) const {
        assert(false);
        // return __format_string(spec, basic_string_view<Ch>(t), ctx);
    }
};
// TODO float

template<> struct formatter<char*, wchar_t>: formatter<void, void> {};
template<> struct formatter<char const*, wchar_t>: formatter<void, void> {};
template<size_t N> struct formatter<char[N], wchar_t>: formatter<void, void> {};
template<class traits, class Allocator>
struct formatter<basic_string<char, traits, Allocator>, wchar_t>: formatter<void, void> {};
template<class traits>
struct formatter<basic_string_view<char, traits>, wchar_t>: formatter<void, void> {};

}  // namespace std
