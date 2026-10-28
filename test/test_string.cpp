#include "tests.hpp"

TEST(string_ctor) {
    (1 == 2) ? void()
             : fail_test_2(
                   get_name(), "/home/massimo/projects/freestanding/test/test_string.cpp", 4,
                   "==", "1", "2", 1, 2
               );
}

TEST_MAIN()