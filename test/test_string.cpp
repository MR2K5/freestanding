#include "gtest.hpp"
#include <print>

TEST(string, ctor) {
    SKIP();
    do {
        auto const& _a = (1);
        auto const& _b = (2);
        if (!(_a == _b)) {
            fail_test_2(
                _a, _b,
                "1"
                "=="
                "2"
            );
        }
    } while (false);
}

TEST(string, dtor) {
    CHECK_EQ(3, 3);
}

TEST_MAIN()