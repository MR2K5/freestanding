#pragma once

#include <__format/core.hpp>
#include <__format/formatter.hpp>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace std {

// on_text is called to output raw text (string_view/Char)
// on_format is called with the arg id of the argument to be formatted
template<class Char>
constexpr void
__do_vformat(basic_format_parse_context<Char>& pc, auto&& on_text, auto&& on_format) {
    auto beg = pc.begin();
    auto end = pc.end();
    while (1) {
        basic_string_view<Char> to_find(STATICALLY_WIDEN(Char, "{}"));
        auto next_capture = ranges::find_first_of(beg, end, to_find.begin(), to_find.end());

        on_text(basic_string_view<Char>(beg, next_capture));
        beg = next_capture;

        if (beg == end) break;

        // Now we point to '{' or '}'
        if (beg + 1 == end) _THROW(format_error("Unbalanced braces {}"));
        if (*beg == *(beg + 1)) {
            // Escaped, emit raw brace
            on_text(*beg);
            beg += 2;
            continue;
        }

        if (*beg == Char('}')) _THROW(format_error("Unmatched closing '}'"));
        ++beg;

        // Need to parse arg-id
        size_t id       = 0;
        bool has_manual = false;
        while (beg != end && *beg >= Char('0') && *beg <= Char('9')) {
            id = id * 10 + (*beg - Char('0'));
            ++beg;
            has_manual = true;
        }

        if (beg != end && (*beg == Char(':') || *beg == Char('}'))) {
            if (has_manual)
                pc.check_arg_id(id);
            else
                id = pc.next_arg_id();
        } else {
            _THROW(format_error("invalid arg-id"));
        }

        bool const has_spec = *beg == Char(':');
        if (has_spec) ++beg;

        pc.advance_to(beg);

        // pc is already captured
        on_format(id);

        // On_format may advance pc
        beg = pc.begin();
        if (beg == end || *beg != Char('}')) _THROW(format_error("Unclosed capture group"));
        ++beg;
    }
}

template<class Char, class T> consteval __detail::__dynamic_types __arg_type_to_enum() noexcept {
    using enum __detail::__dynamic_types;
    using TD = remove_const_t<T>;

    if constexpr (same_as<bool, TD>) {
        return bool_;
    } else if constexpr (same_as<TD, char> && same_as<Char, wchar_t>) {
        return int_;
    } else if constexpr (signed_integral<T> && sizeof(TD) <= sizeof(int)) {
        return int_;
    } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned)) {
        return unsigned_;
    } else if constexpr (signed_integral<TD> && sizeof(TD) <= sizeof(long long)) {
        return long_long_;
    } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned long long)) {
        return unsigned_long_long_;
    } else if constexpr (is_floating_point_v<TD>) {
        if constexpr (same_as<TD, float>)
            return float_;
        else if constexpr (same_as<TD, double>)
            return double_;
        else if constexpr (same_as<TD, long double>)
            return long_double_;
        else
            return __detail::__dynamic_types();
    } else if constexpr (
        (__is_specialization_of_v<basic_string_view, TD>
         || __is_specialization_of_v<basic_string, TD>)
        && requires { requires same_as<typename TD::value_type, Char>; }
    ) {
        return basic_string_view_;
    } else if constexpr (same_as<decay_t<TD>, Char*> || same_as<decay_t<TD>, Char const*>) {
        return char_type_cptr_;
    } else if constexpr (is_void_v<remove_pointer_t<T>> || is_null_pointer_v<T>) {
        return void_cptr_;
    } else {
        return __detail::__dynamic_types();
    }
}

template<class Char, class T> consteval auto __arg_to_formatter_type() noexcept {
    using TD = remove_const_t<T>;

    if constexpr (same_as<bool, TD>) {
        return type_identity<bool>();
    } else if constexpr (same_as<TD, char> && same_as<Char, wchar_t>) {
        return type_identity<int>();
    } else if constexpr (signed_integral<T> && sizeof(TD) <= sizeof(int)) {
        return type_identity<int>();
    } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned)) {
        return type_identity<unsigned>();
    } else if constexpr (signed_integral<TD> && sizeof(TD) <= sizeof(long long)) {
        return type_identity<long long>();
    } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned long long)) {
        return type_identity<unsigned long long>();
    } else if constexpr (is_floating_point_v<TD>) {
        if constexpr (same_as<TD, float>)
            return type_identity<float>();
        else if constexpr (same_as<TD, double>)
            return type_identity<double>();
        else if constexpr (same_as<TD, long double>)
            return type_identity<long double>();
        else
            return type_identity<decay_t<TD>>();
    } else if constexpr (
        (__is_specialization_of_v<basic_string_view, TD>
         || __is_specialization_of_v<basic_string, TD>)
        && requires { requires same_as<typename TD::value_type, Char>; }
    ) {
        return type_identity<basic_string_view<Char>>();
    } else if constexpr (same_as<decay_t<TD>, Char*> || same_as<decay_t<TD>, Char const*>) {
        return type_identity<Char const*>();
    } else if constexpr (is_void_v<remove_pointer_t<T>> || is_null_pointer_v<T>) {
        return type_identity<void const*>();
    } else {
        return type_identity<decay_t<TD>>();
    }
}

template<class... Args, class Char>
consteval void __do_vformat_compiletime_check(basic_string_view<Char> fmt) {
    static constexpr std::array<__detail::__dynamic_types, sizeof...(Args)> arg_types = {
        __arg_type_to_enum<Char, Args>()...
    };
    constexpr auto checker = [](size_t id, __detail::__dynamic_types allowed) consteval -> bool {
        return to_underlying(arg_types[id]) & to_underlying(allowed);
    };

    static constexpr std::array<void (*)(basic_format_parse_context<Char>&), sizeof...(Args)>
        parse_funcs = {+[](basic_format_parse_context<Char>& pc) {
            formatter<typename decltype(__arg_to_formatter_type<Char, Args>())::type, Char> f;
            pc.advance_to(f.parse(pc));
        }...};

    basic_format_parse_context<Char> pc(fmt, sizeof...(Args), +checker);
    __do_vformat(pc, [](auto) noexcept {}, [&](size_t id) { parse_funcs[id](pc); });
}

template<class Iter, class Char>
constexpr void __do_vformat_runtime(Iter out, basic_string_view<Char> fmt, auto args) {
    basic_format_context<Iter, Char> ctx(args, std::move(out));
    basic_format_parse_context<Char> pc(fmt, args.__size(), nullptr);
    __do_vformat(
        pc,
        [&]<class T>(T s) {
            auto out = ctx.out();
            if constexpr (__is_specialization_of_v<basic_string_view, T>) {
                if constexpr (same_as<__fmt_iter_for<Char>, Iter>) {
                    *out++ = s;
                } else {
                    for (auto c: s) *out++ = c;
                }
            } else {
                *out++ = s;
            }
            ctx.advance_to(std::move(out));
        },
        [&](size_t id) {
            ctx.arg(id).visit([&]<class T>(T const& arg) {
                if constexpr (same_as<T, monostate>) {
                    _THROW(format_error("arg-id out of range"));
                } else if constexpr (
                    same_as<T, typename basic_format_arg<basic_format_context<Iter, Char>>::handle>
                ) {
                    arg.format(pc, ctx);
                } else {
                    std::formatter<T, Char> f;
                    pc.advance_to(f.parse(pc));
                    ctx.advance_to(f.format(arg, ctx));
                }
            });
        }
    );
}

template<class Char> basic_string<Char> __vformat_string(basic_string_view<Char> fmt, auto args) {
    __detail::__format_buffer_to_string<Char> buffer;
    __do_vformat_runtime(buffer.out(), fmt, args);
    buffer.flush();
    return std::move(buffer.str);
}

template<class Out, class Char>
basic_string<Char> __vformat_iter(Out out, basic_string_view<Char> fmt, auto args) {
    __detail::__format_buffer<Char, Out> buffer(std::move(out));
    __do_vformat_runtime(buffer.out(), fmt, args);
    buffer.flush();
    return std::move(buffer.output_it);
}

template<class Out> struct format_to_n_result {
    Out out;
    iter_difference_t<Out> size;
};

template<class Out, class Char>
constexpr format_to_n_result<Out>
__vformat_to_n(Out out, iter_difference_t<Out> n, basic_string_view<Char> fmt, auto args) {
    __detail::__format_buffer_n<Char, Out> buffer(std::move(out), n);
    __do_vformat_runtime(buffer.out(), fmt, args);
    buffer.flush();
    return {std::move(buffer.output_it), buffer.written};
}

template<class Char> constexpr size_t __formatted_size(basic_string_view<Char> fmt, auto args) {
    __detail::__format_buffer_size<Char> buffer;
    __do_vformat_runtime(buffer.out(), fmt, args);
    buffer.flush();
    return buffer.written;
}

constexpr string vformat(string_view fmt, format_args args) {
    return __vformat_string(fmt, args);
}
// constexpr wstring vformat(wstring_view fmt, wformat_args args) {
//     return __vformat_string(fmt, args);
// }

template<class Out> constexpr Out vformat_to(Out out, string_view fmt, format_args args) {
    return __vformat_iter(std::move(out), fmt, args);
}

// template<class Out> constexpr Out vformat_to(Out out, wstring_view fmt, wformat_args args) {
//     return __vformat_iter(std::move(out), fmt, args);
// }

template<class charT> struct __dynamic_format_string {
private:
    basic_string_view<charT> str;

public:
    constexpr __dynamic_format_string(basic_string_view<charT> s) noexcept: str(s) {}
    __dynamic_format_string(__dynamic_format_string const&)            = delete;
    __dynamic_format_string& operator=(__dynamic_format_string const&) = delete;
};

constexpr __dynamic_format_string<char> dynamic_format(string_view fmt) noexcept {
    return fmt;
}
constexpr __dynamic_format_string<wchar_t> dynamic_format(wstring_view fmt) noexcept {
    return fmt;
}

template<class charT, class... Args> struct basic_format_string {
private:
    basic_string_view<charT> str;

public:
    template<convertible_to<basic_string_view<charT>> T>
    consteval basic_format_string(T const& s): str(s) {
        __do_vformat_compiletime_check<Args...>(str);
    }

    constexpr basic_format_string(__dynamic_format_string<charT> s) noexcept: str(s.str) {}

    constexpr basic_string_view<charT> get() const noexcept { return str; }
};

template<class... As> using format_string  = basic_format_string<char, As...>;
template<class... As> using wformat_string = basic_format_string<wchar_t, As...>;

template<class... Args>
constexpr string format(type_identity_t<format_string<Args...>> fmt, Args&&... args) {
    return vformat(fmt.get(), make_format_args(args...));
}
// template<class... Args> constexpr wstring format(type_identity_t<wformat_string<Args...>> fmt,
// Args&&... args) {
//     return vformat(fmt.get(), make_wformat_args(args...));
// }

// No locale overloads

template<class Out, class... Args>
constexpr Out format_to(Out out, type_identity_t<format_string<Args...>> fmt, Args&&... args)
    requires output_iterator<Out, typename decltype(fmt)::value_type> {
    return __vformat_iter(std::move(out), fmt.get(), make_format_args(args...));
}
// template<class Out, class... Args>
// constexpr Out format_to(Out out, type_identity_t<wformat_string<Args...>> fmt, Args&&... args)
//     requires output_iterator<Out, typename decltype(fmt)::value_type> {
//     return __vformat_iter(std::move(out), fmt.get(), make_wformat_args(args...));
// }

template<class Out, class... Args>
constexpr format_to_n_result<Out> format_to_n(
    Out out, iter_difference_t<Out> n, type_identity_t<format_string<Args...>> fmt, Args&&... args
) requires output_iterator<Out, typename decltype(fmt)::value_type> {
    return __vformat_to_n(std::move(out), n, fmt.get(), make_format_args(args...));
}

// template<class Out, class... Args>
// constexpr format_to_n_result<Out>
// format_to_n(Out out, iter_difference_t<Out> n, type_identity_t<wformat_string<Args...>> fmt,
// Args&&... args)
//     requires output_iterator<Out, typename decltype(fmt)::value_type> {
//     return __vformat_to_n(std::move(out), n, fmt.get(), make_wformat_args(args...));
// }

template<class... Args>
constexpr size_t formatted_size(type_identity_t<format_string<Args...>> fmt, Args&&... args) {
    return __formatted_size(fmt.get(), make_format_args(args...));
}

// template<class... Args>
// constexpr size_t formatted_size(type_identity_t<wformat_string<Args...>> fmt, Args&&... args) {
//     return __formatted_size(fmt.get(), make_wformat_args(args...));
// }

}  // namespace std
