#pragma once

#include "__config.hpp"
#include <cstddef>
#include <exception>
#include <print>
#include <source_location>
#include <string_view>

namespace test {

template<size_t N> struct fixed_string {
    char buf[N]{};

    constexpr operator std::string_view() const noexcept { return {buf, N}; }
};

struct test_base;
constinit inline test_base* test_chain = nullptr;

constinit thread_local inline test_base* current_test = nullptr;

struct test_base {
    test_base* next_test = nullptr;
    size_t id            = 0;
    bool failed          = false;
    bool skipped         = false;

    char const* suite;
    char const* test_name;

    std::optional<char const*> fail_file;
    std::optional<int> fail_line;
    std::optional<std::string> skip_reason;
    std::optional<std::string> reason;
    std::optional<std::string> wanted;
    std::optional<std::string> found;
    std::optional<char const*> source;

    constinit inline static size_t id_source = 0;

    void init_test(char const* s, char const* n, std::source_location loc = std::source_location::current()) {
        fail_file = loc.file_name();
        fail_line = loc.line();
        id        = ++id_source;

        next_test  = test_chain;
        test_chain = this;

        suite = s;
        test_name = n;
    }

    template<class T1, class T2>
    void fail_test_2(
        T1 const& want, T2 const& got, char const* src,
        std::source_location loc = std::source_location::current()
    ) {
        failed = true;
        fail_file = loc.file_name();
        fail_line = loc.line();
        if constexpr (std::formattable<T1, char>) { wanted = std::format("{}", want); }
        if constexpr (std::formattable<T2, char>) { found = std::format("{}", got); }
        source = src;
    }

    void skip(char const* reason = "") {
        skipped = true;
        skip_reason = reason;
    }

    virtual void run()                            = 0;

protected:
    ~test_base() = default;
};

#define CHECK2_impl(op, a, b)                                                                      \
    do {                                                                                           \
        auto const& _a = (a);                                                                      \
        auto const& _b = (b);                                                                      \
        if (!(_a op _b)) { ::test::current_test->fail_test_2(_a, _b, #a #op #b); }                                       \
    } while (false)

#define CHECK_EQ(a, b) CHECK2_impl(==, a, b)
#define CHECK_NE(a, b) CHECK2_impl(!=, a, b)
#define CHECK_LT(a, b) CHECK2_impl(<, a, b)
#define CHECK_GT(a, b) CHECK2_impl(>, a, b)
#define CHECK_LE(a, b) CHECK2_impl(<=, a, b)
#define CHECK_GE(a, b) CHECK2_impl(>=, a, b)

#define TEST(section, name)                                                                        \
    struct __test_##section##__##name##_t: ::test::test_base {                                     \
        void run() override;                                                                       \
    };                                                                                             \
    [[gnu::constructor]] void __register_##name() {                                                \
        static __test_##section##__##name##_t _tester;                                             \
        _tester.init_test(#section, #name);                                                                       \
    }                                                                                              \
    inline void __test_##section##__##name##_t::run()

}  // namespace test

#define SKIP() ::test::current_test->skip()

#include "gtest.hpp"