#include <cassert>
#include <charconv>
#include <cstdlib>

void __assert_fail(
    [[maybe_unused]] char const* file, [[maybe_unused]] char const* expr,
    [[maybe_unused]] char const* func, [[maybe_unused]] int line
) {
    char line_s[64]{};
    std::to_chars(line_s, line_s + std::size(line_s), line);

    __debug_print("Assertion failed in ");
    __debug_print(func);
    __debug_print(" (");
    __debug_print(file);
    __debug_print(":");
    __debug_print(line_s);
    __debug_print("\n");
    __debug_print(expr);
    __debug_print("\n");
    std::_Exit(2);
}
