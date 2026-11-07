#pragma once

#include <__algorithm/mutating.hpp>
#include <__config.hpp>
#include <concepts>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#ifdef __STDC_MB_MIGHT_NEQ_WC
#  error "Narrow and wide char must be converted"
#endif

template<class T>
consteval auto __statically_widen(auto c, auto c8, auto c16, auto c32, auto wc) noexcept {
    if constexpr (std::same_as<T, char>)
        return c;
    else if constexpr (std::same_as<T, char8_t>)
        return c8;
    else if constexpr (std::same_as<T, char16_t>)
        return c16;
    else if constexpr (std::same_as<T, char32_t>)
        return c32;
    else if constexpr (std::same_as<T, wchar_t>)
        return wc;
    else
        static_assert(false, "Unknown character type");
}

#define STATICALLY_WIDEN(type, str) __statically_widen<type>(str, u8##str, u##str, U##str, L##str)

namespace std {

class format_error: public runtime_error {
public:
    using runtime_error::runtime_error;
};

namespace __detail {

template<class CharT> struct __format_buffer_base {
    constexpr explicit __format_buffer_base(CharT* initial_ptr, CharT* initial_end) noexcept
        : cur(initial_ptr), end(initial_end) {}

    constexpr virtual ~__format_buffer_base() = default;

    constexpr void write(CharT c) {
        if (cur == end)
            __flush_and_write({std::addressof(c), 1});
        else
            *cur++ = c;
    }

    constexpr void write(basic_string_view<CharT> sv) {
        auto const remaining = static_cast<size_t>(end - cur);
        if (sv.size() <= remaining) {
            char_traits<CharT>::copy(cur, sv.data(), sv.size());
            cur += sv.size();
        } else {
            __flush_and_write(sv);
        }
    }

    constexpr void flush() { __flush_and_write({}); }

    struct iter {
        using iterator_concept  = output_iterator_tag;
        using iterator_category = output_iterator_tag;
        using value_type        = void;
        using difference_type   = ptrdiff_t;
        using reference         = void;

        constexpr iter& operator++() noexcept { return *this; }
        constexpr iter operator++(int) noexcept { return *this; }
        constexpr void operator=(CharT c) { base->write(c); }
        constexpr void operator=(basic_string_view<CharT> sv) { base->write(sv); }
        constexpr iter& operator*() noexcept { return *this; }

        __format_buffer_base* base = nullptr;
    };

    constexpr iter out() noexcept { return iter{this}; }

protected:
    CharT* cur;
    CharT* end;

    // Flushes the current characters in the buffer. Then writes sv to the output (or the buffer).
    constexpr virtual void __flush_and_write(basic_string_view<CharT>) = 0;
};

// ---------------------------------------------------------------------------
// 1. Generic Iterator Buffer (Fixed chunk flusher)
// ---------------------------------------------------------------------------
template<class CharT, class Out> struct __format_buffer final: __format_buffer_base<CharT> {
    static constexpr size_t bufsize = 64;
    alignas(max_align_t) CharT storage[bufsize];
    Out output_it;

    explicit constexpr __format_buffer(Out out) noexcept
        : __format_buffer_base<CharT>(storage, storage + bufsize), output_it(std::move(out)) {}

    constexpr void __flush_and_write(basic_string_view<CharT> sv) override {
        // First flush buffer
        if (this->cur != storage)
            output_it = std::move(ranges::copy(storage, this->cur, std::move(output_it)).out);

        this->cur = storage;
        // End never changes
        // Then write sv
        if (!sv.empty()) output_it = std::move(ranges::copy(sv, std::move(output_it)).out);
    }
};

// ---------------------------------------------------------------------------
// 2. Bounded Iterator Buffer (Format to N with total size tracking)
// ---------------------------------------------------------------------------
template<class CharT, class Out> struct __format_buffer_n final: __format_buffer_base<CharT> {
    static constexpr size_t bufsize = 64;
    alignas(max_align_t) CharT storage[bufsize];
    Out output_it;
    iter_difference_t<Out> max_size;
    iter_difference_t<Out> written = 0;

    explicit constexpr __format_buffer_n(Out out, iter_difference_t<Out> n) noexcept
        : __format_buffer_base<CharT>(storage, storage + bufsize), output_it(std::move(out)),
          max_size(std::max<iter_difference_t<Out>>(0, n)) {}

    constexpr void __flush_and_write(basic_string_view<CharT> sv) override {
        // 2 steps:
        auto impl = [&](basic_string_view<CharT> s) {
            if (written < max_size) {
                auto to_write =
                    std::min(static_cast<iter_difference_t<Out>>(s.size()), max_size - written);
                if (to_write)
                    output_it =
                        std::move(ranges::copy_n(s.begin(), to_write, std::move(output_it)).out);
            }
            written += s.size();
        };

        // Flush:
        impl(basic_string_view<CharT>(storage + 0, this->cur));

        // Write
        impl(sv);
    }
};

// ---------------------------------------------------------------------------
// 3. Counting Buffer (For std::formatted_size, no writes)
// ---------------------------------------------------------------------------
template<class CharT> struct __format_buffer_size final: __format_buffer_base<CharT> {
    alignas(max_align_t) CharT black_hole[64];
    size_t written = 0;

    explicit constexpr __format_buffer_size() noexcept
        : __format_buffer_base<CharT>(black_hole, black_hole + std::size(black_hole)) {}

    constexpr void __flush_and_write(basic_string_view<CharT> sv) noexcept override {
        written   += this->cur - black_hole;
        written   += sv.size();
        this->cur  = black_hole;
    }
};

// ---------------------------------------------------------------------------
// 4. Direct String Target (Writes straight into std::basic_string capacity)
// ---------------------------------------------------------------------------
template<class CharT> struct __format_buffer_to_string final: __format_buffer_base<CharT> {
    std::basic_string<CharT> str;

    constexpr explicit __format_buffer_to_string(): __format_buffer_base<CharT>(nullptr, nullptr) {
        sync_ptrs();
    }

    constexpr void __flush_and_write(basic_string_view<CharT> sv) override {
        // Flush:
        str.__format_set_size_direct(this->cur - str.data());  // sets null

        // Write
        str.append(sv);
        sync_ptrs();
    }

    constexpr void sync_ptrs() noexcept {
        this->cur = str.data() + str.size();
        this->end = str.data() + str.capacity();
    }
};

// ---------------------------------------------------------------------------
// 5. Bounded String Target
// ---------------------------------------------------------------------------
template<class CharT> struct __format_buffer_to_string_n final: __format_buffer_base<CharT> {
    std::basic_string<CharT> str;
    size_t max_size;
    size_t written = 0;
    alignas(max_align_t) CharT black_hole[64];

    constexpr explicit __format_buffer_to_string_n(size_t max)
        : __format_buffer_base<CharT>(nullptr, nullptr), max_size(max) {
        size_t initial_reserve = std::min(max, size_t(64));
        str.reserve(initial_reserve);
        sync_ptrs();
    }

    constexpr void __flush_and_write(basic_string_view<CharT> sv) override {
        // Flush
        auto in_buf = this->cur - (str.data() + str.size());
        if (written < max_size) {
            auto to_write = std::min(size_t(in_buf), max_size - written);
            str.__format_set_size_direct(to_write);
        }
        written += in_buf;

        // Write
        if (written < max_size) {
            auto to_write = std::min(sv.size(), max_size - written);
            str.append(sv.substr(0, to_write));
        }
        written += sv.size();
        sync_ptrs();
    }

private:
    constexpr void sync_ptrs() noexcept {
        this->cur = str.data() + str.size();
        this->end = str.data() + str.capacity();
    }
};

enum class [[clang::enum_extensibility(closed)]] __dynamic_types {
    none,
    bool_               = 1,
    char_type_          = 2,
    int_                = 4,
    unsigned_           = 8,
    long_long_          = 16,
    unsigned_long_long_ = 32,
    float_              = 64,
    double_             = 128,
    long_double_        = 256,
    char_type_cptr_     = 512,
    basic_string_view_  = 1024,
    void_cptr_          = 2048,
    invalid             = 4096,
};

constexpr __dynamic_types& operator|=(__dynamic_types& a, __dynamic_types b) noexcept {
    a = __dynamic_types(std::to_underlying(a) | std::to_underlying(b));
    return a;
}

template<class CT, class... Ts> consteval __dynamic_types __format_types_to_enum() noexcept {
    __dynamic_types res{};
    using enum __dynamic_types;

    if constexpr ((is_same_v<bool, Ts> || ...)) {
        res |= bool_;
    } else if constexpr ((is_same_v<CT, Ts> || ...)) {
        res |= char_type_;
    } else if constexpr ((is_same_v<int, Ts> || ...)) {
        res |= int_;
    } else if constexpr ((is_same_v<unsigned, Ts> || ...)) {
        res |= unsigned_;
    } else if constexpr ((is_same_v<long long, Ts> || ...)) {
        res |= long_long_;
    } else if constexpr ((is_same_v<unsigned long long, Ts> || ...)) {
        res |= unsigned_long_long_;
    } else if constexpr ((is_same_v<float, Ts> || ...)) {
        res |= float_;
    } else if constexpr ((is_same_v<double, Ts> || ...)) {
        res |= double_;
    } else if constexpr ((is_same_v<long double, Ts> || ...)) {
        res |= long_double_;
    } else if constexpr ((is_same_v<CT const*, Ts> || ...)) {
        res |= char_type_cptr_;
    } else if constexpr ((is_same_v<basic_string_view<CT>, Ts> || ...)) {
        res |= basic_string_view_;
    } else if constexpr ((is_same_v<void const*, Ts> || ...)) {
        res |= void_cptr_;
    }
    return res;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexceptions"
constexpr void __not_constexpr(char const* msg) noexcept { // NOLINT
    if consteval { _THROW(msg); }
}
#pragma clang diagnostic pop

}  // namespace __detail

template<class charT> class [[clang::no_specializations]] basic_format_parse_context {
public:
    using char_type      = charT;
    using const_iterator = basic_string_view<charT>::const_iterator;
    using iterator       = const_iterator;

private:
    iterator begin_;
    iterator end_;
    enum indexing { unknown, manual, automatic };
    indexing indexing_  = unknown;
    size_t next_arg_id_ = 0;

    using dynamic_spec_checker    = bool (*)(size_t id, __detail::__dynamic_types types);
    size_t num_args_              = 0;
    dynamic_spec_checker checker_ = nullptr;

public:
    constexpr explicit basic_format_parse_context(basic_string_view<charT> fmt) noexcept
        : begin_(fmt.begin()), end_(fmt.end()) {}

    constexpr explicit basic_format_parse_context(
        basic_string_view<char_type> fmt, size_t n_args, dynamic_spec_checker func
    ) noexcept
        : begin_(fmt.begin()), end_(fmt.end()), num_args_(n_args), checker_(func) {}

    basic_format_parse_context(basic_format_parse_context const&)            = delete;
    basic_format_parse_context& operator=(basic_format_parse_context const&) = delete;

    constexpr const_iterator begin() const noexcept { return begin_; }
    constexpr const_iterator end() const noexcept { return end_; }
    constexpr void advance_to(const_iterator it) { begin_ = it; }

    constexpr size_t next_arg_id() {
        if (indexing_ == manual) {
            __detail::__not_constexpr("cannot mix manual and automatic indexing");
            _THROW(std::format_error("cannot mix manual and automatic indexing"));
        } else {
            indexing_ = automatic;
            if (next_arg_id_ >= num_args_)
                __detail::__not_constexpr("Current argument greater than arg count");
            return next_arg_id_++;
        }
    }
    constexpr void check_arg_id(size_t id) {
        if (indexing_ == automatic) {
            __detail::__not_constexpr("cannot mix manual and automatic indexing");
            _THROW(std::format_error("cannot mix manual and automatic indexing"));
        } else {
            if (id >= num_args_) __detail::__not_constexpr("Argument id greater that arg count");
        }
    }

    template<class... Ts> constexpr void check_dynamic_spec(size_t id) noexcept {
        static_assert(
            sizeof...(Ts) >= 1
            && (__detail::is_one_of_v<
                    Ts, bool, char_type, int, unsigned int, long long int, unsigned long long int,
                    float, double, long double, char_type const*, basic_string_view<char_type>,
                    void const*>
                && ...)
        );
        if consteval {
            if (id >= num_args_ || !checker_
                || !checker_(id, __detail::__format_types_to_enum<Ts...>()))
                __detail::__not_constexpr("Dynamic specifier has unmatching type");
        }
    }

    constexpr void check_dynamic_spec_integral(size_t id) noexcept {
        check_dynamic_spec<int, unsigned int, long long int, unsigned long long int>(id);
    }
    constexpr void check_dynamic_spec_string(size_t id) noexcept {
        check_dynamic_spec<char_type const*, basic_string_view<char_type>>(id);
    }
};

template<
    class T, class Context,
    class Formatter = typename Context::template formatter_type<remove_const_t<T>>>
concept __formattable_with = semiregular<Formatter>
                          && requires(
                                 Formatter& f, Formatter const& cf, T&& t, Context fc,
                                 basic_format_parse_context<typename Context::char_type> pc
                          ) {
                                 { f.parse(pc) } -> same_as<typename decltype(pc)::iterator>;
                                 { cf.format(t, fc) } -> same_as<typename Context::iterator>;
                             };

template<class Ctx> class basic_format_arg {
    using char_type = Ctx::char_type;

public:
    class handle {
        void const* ptr_;
        void (*format_)(basic_format_parse_context<char_type>&, Ctx&, void const*);

        template<class T> requires(!same_as<T, handle>) constexpr explicit handle(T& val) noexcept
            : ptr_(std::addressof(val)),
              format_([](basic_format_parse_context<char_type>& p, Ctx& ctx, void const* ptr) {
                  using TD = remove_const_t<T>;
                  using TQ = conditional_t<__formattable_with<TD const, Ctx>, TD const, TD>;
                  typename Ctx::template formatter_type<TD> f;
                  p.advance_to(f.parse(p));
                  ctx.advance_to(f.format(*const_cast<TQ*>(static_cast<TD const*>(ptr)), ctx));
              }) {}

    public:
        constexpr void format(basic_format_parse_context<char_type>& p, Ctx& ctx) const {
            format_(p, ctx, ptr_);
        }
    };

private:
    variant<
        monostate, bool, char_type, int, unsigned int, long long int, unsigned long long int, float,
        double, long double, char_type const*, basic_string_view<char_type>, void const*, handle>
        value_;

public:
    template<class T> constexpr explicit basic_format_arg(T& v) noexcept {
        static_assert(__formattable_with<T, Ctx>);
        using TD = remove_const_t<T>;

        if constexpr (same_as<bool, TD>) { // NOLINT
            value_ = v;
        } else if constexpr (same_as<TD, char> && same_as<char_type, wchar_t>) {
            value_ = static_cast<wchar_t>(static_cast<unsigned char>(v));
        } else if constexpr (signed_integral<TD> && sizeof(TD) <= sizeof(int)) {
            value_ = static_cast<int>(v);
        } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned)) {
            value_ = static_cast<unsigned>(v);
        } else if constexpr (signed_integral<TD> && sizeof(TD) <= sizeof(long long)) {
            value_ = static_cast<long long>(v);
        } else if constexpr (unsigned_integral<TD> && sizeof(TD) <= sizeof(unsigned long long)) {
            value_ = static_cast<unsigned long long>(v);
        } else if constexpr (is_floating_point_v<TD>) {
            value_ = v;
        } else if constexpr (
            (__is_specialization_of_v<basic_string_view, TD>
             || __is_specialization_of_v<basic_string, TD>)
            && requires { requires same_as<typename TD::value_type, char_type>; }
        ) {
            value_ = basic_string_view<char_type>(v.data(), v.size());
        } else if constexpr (
            same_as<decay_t<TD>, char_type*> || same_as<decay_t<TD>, char_type const*>
        ) {
            value_ = static_cast<char_type const*>(v);
        } else if constexpr (is_void_v<remove_pointer_t<T>> || is_null_pointer_v<T>) {
            value_ = static_cast<void const*>(v);
        } else {
            value_ = handle(v);
        }
    }

public:
    constexpr basic_format_arg() noexcept = default;

    constexpr explicit operator bool() const noexcept {
        return !std::holds_alternative<monostate>(value_);
    }

    template<class Visitor>
    constexpr decltype(auto) visit(this basic_format_arg arg, Visitor&& vis) {
        return arg.value_.visit(FWD(vis));
    }

    template<class R, class Visitor> constexpr R visit(this basic_format_arg arg, Visitor&& vis) {
        return arg.value_.template visit<R>(FWD(vis));
    }
};

template<class T, class charT = char> struct formatter {
    formatter()                      = delete;
    formatter(formatter const&)      = delete;
    void operator=(formatter const&) = delete;
};

template<class T> constexpr bool enable_nonlocking_formatter_optimization = false;

template<class Ctx, class... As> struct __format_arg_store {
    array<basic_format_arg<Ctx>, sizeof...(As)> args;
};

// TODO __make_format_args

template<class Ctx> class basic_format_args {
    // TODO here we could optimize by storing the index 4-bits at a time explicitly. and then just
    // have an array of unions tms. We can have __format_arg_store have the args in whichever way we
    // need.

    basic_format_arg<Ctx> const* args;
    size_t n;

public:
    template<class... As>
    constexpr basic_format_args(__format_arg_store<Ctx, As...> const& st) noexcept
        : args(st.args.data()), n(st.args.size()) {}

    constexpr basic_format_arg<Ctx> get(size_t id) const noexcept {
        return id < n ? args[id] : basic_format_arg<Ctx>();
    }

    constexpr size_t __size() const noexcept { return n; }
};

template<class Context, class... Args>
basic_format_args(__format_arg_store<Context, Args...>) -> basic_format_args<Context>;

template<class Out, class charT> class [[clang::no_specializations]] basic_format_context {
    static_assert(output_iterator<Out, charT const&>);
    basic_format_args<basic_format_context> args_;
    Out out_;

    basic_format_context(basic_format_context const&)            = delete;
    basic_format_context& operator=(basic_format_context const&) = delete;

public:
    using iterator                         = Out;
    using char_type                        = charT;
    template<class T> using formatter_type = formatter<T, charT>;

    constexpr basic_format_context(basic_format_args<basic_format_context> args, Out out) noexcept
        : args_(args), out_(std::move(out)) {}

    constexpr basic_format_arg<basic_format_context> arg(size_t id) const noexcept {
        return args_.get(id);
    }
    // No locales in this lib.
    // std::locale locale();

    constexpr iterator out() { return std::move(out_); }
    constexpr void advance_to(iterator it) { out_ = std::move(it); }

    constexpr size_t __arg_count() const noexcept { return args_.__size(); }
    constexpr void const* __get_args() const noexcept { return &args_; }
};

template<class Ch> using __fmt_iter_for = __detail::__format_buffer_base<Ch>::iter;

using format_parse_context  = basic_format_parse_context<char>;
using wformat_parse_context = basic_format_parse_context<wchar_t>;

using format_context  = basic_format_context<__fmt_iter_for<char>, char>;
using wformat_context = basic_format_context<__fmt_iter_for<wchar_t>, wchar_t>;

using format_args  = basic_format_args<format_context>;
using wformat_args = basic_format_args<wformat_context>;

template<class Ctx = format_context, class... As>
constexpr __format_arg_store<Ctx, As...> make_format_args(As&... as) {
    return __format_arg_store<Ctx, As...>{{basic_format_arg<Ctx>(as)...}};
}

template<class... As>
constexpr __format_arg_store<wformat_context, As...> make_wformat_args(As&... as) {
    return make_format_args<wformat_context>(as...);
}

template<class T, class charT>
concept formattable =
    __formattable_with<remove_reference_t<T>, basic_format_context<__fmt_iter_for<charT>, charT>>;

}  // namespace std
