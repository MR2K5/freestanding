#pragma once

#include "__config.hpp"
#include <cstddef>
#include <exception>
#include <print>
#include <string_view>

namespace test {

template<size_t N> struct fixed_string {
    char buf[N]{};

    constexpr operator std::string_view() const noexcept { return {buf, N}; }
};

struct test_base {
    bool failed          = false;
    test_base* next_test = nullptr;

    void fail_test_2(
        char const* testname, char const* file, int line, char const* op, char const* name1,
        char const* name2, auto const& a1, auto const& a2
    ) {
        failed = true;
        std::println(
            "{}:{} Test {} failed : expected {} {} {}, got {} = {}, {} = {}", file, line, testname,
            name1, op, name2, name1, a1, name2, a2
        );
    }

    void do_run() {
        _TRY {
            run();
        }
        _CATCH(std::exception const& e) {
            failed = true;
            std::println(
                "Test {} failed with an exception of type {}: {}", get_name(), typeid(e).name(),
                e.what()
            );
        }
        _CATCHALL {
            failed = true;
            std::println("Test {} failed with an exception", get_name());
        }
    }

    virtual void run()                            = 0;
    virtual char const* get_name() const noexcept = 0;

protected:
    ~test_base() = default;
};

constinit inline test_base* test_chain = nullptr;

#define CHECK2_impl(op, a, b)                                                                      \
    do {                                                                                           \
        auto const& _a = (a);                                                                      \
        auto const& _b = (b);                                                                      \
        if (!(_a op _b)) { fail_test_2(get_name(), __FILE__, __LINE__, #op, #a, #b, _a, _b); }     \
    } while (false)

#define CHECK_EQ(a, b) CHECK2_impl(==, a, b)
#define CHECK_NE(a, b) CHECK2_impl(!=, a, b)
#define CHECK_LT(a, b) CHECK2_impl(<, a, b)
#define CHECK_GT(a, b) CHECK2_impl(>, a, b)
#define CHECK_LE(a, b) CHECK2_impl(<=, a, b)
#define CHECK_GE(a, b) CHECK2_impl(>=, a, b)

#define TEST(name)                                                                                 \
    struct __test_##name##_t: ::test::test_base {                                                  \
        char const* get_name() const noexcept override { return #name; }                           \
        void run() override;                                                                       \
    };                                                                                             \
    [[gnu::constructor]] void __register_##name() {                                                \
        static __test_##name##_t _tester;                                                          \
        _tester.next_test  = ::test::test_chain;                                                   \
        ::test::test_chain = &_tester;                                                             \
    }                                                                                              \
    inline void __test_##name##_t::run()

#define TEST_MAIN()                                                                                \
    extern "C" [[gnu::used]] int main() {                                                                        \
        bool has_failed = false;                                                                   \
                                                                                                   \
        while (::test::test_chain) {                                                               \
            ::test::test_chain->do_run();                                                          \
            if (::test::test_chain->failed) has_failed = true;                                     \
            ::test::test_chain = ::test::test_chain->next_test;                                            \
        }                                                                                          \
                                                                                                   \
        return has_failed ? 1 : 0;                                                                 \
    }

}  // namespace test
