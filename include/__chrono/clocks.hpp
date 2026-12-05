#pragma once

#include <__chrono/core.hpp>
#include <cstdint>

namespace std::chrono {

class steady_clock {
public:
    using rep                       = int_fast32_t;
    using period                    = _CHRONO_STEADY_CLOCK_PERIOD;
    using duration                  = chrono::duration<rep, period>;
    using time_point                = chrono::time_point<steady_clock, duration>;
    static constexpr bool is_steady = true;

    static time_point now() noexcept;
};

}  // namespace std::chrono
