

#include <__format/functions.hpp>
#include <format>
#include <string>
#include <type_traits>

long long volatile write = 0;
long long volatile r2    = 65;
long long volatile r1    = 45;

extern "C" int main() {

    auto x = 970;
    auto s = std::format("Hello {:c}", x);
    std::__debug_print(s.data());

    return 0;
}
