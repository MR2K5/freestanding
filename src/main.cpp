

#include <__format/functions.hpp>
#include <format>
#include <print>
#include <string>
#include <type_traits>

long long volatile write = 0;
long long volatile r2    = 65;
long long volatile r1    = 45;

extern "C" int main() {

    std::print("Hello {}!", "World!");

    return 0;
}
