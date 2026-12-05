
#include <chrono>
#include <cstddef>
#include <format>
#include <memory>
#include <numeric>
#include <simd>
#include <type_traits>
#include <utility>

#include "math/fpclass.hpp"
#include "src/math/exp.hpp"

#pragma clang diagnostic ignored "-Wunused"


struct A {};

namespace simd = std::simd;

extern auto
testfunc(std::function_ref<int(long, float)>& f) {
    return f(3l, 5.f);
}

using F = void(int);

template<class> struct TEST;

template<class R, class... As> struct TEST<R(As...)> {
    using type = R;
};

extern "C" int main() {
    using X= TEST<F>::type;

    return 0;
}


