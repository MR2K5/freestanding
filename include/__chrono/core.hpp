#pragma once

#include <cstdint>
#include <limits>
#include <ratio>
#include <type_traits>

namespace std::chrono {

template<class Rep> struct treat_as_floating_point: is_floating_point<Rep> {};
template<class Rep> constexpr bool treat_as_floating_point_v = treat_as_floating_point<Rep>::value;

template<class Rep> struct duration_values {
public:
    static constexpr Rep zero() noexcept { return Rep(0); }
    static constexpr Rep min() noexcept { return numeric_limits<Rep>::lowest(); }
    static constexpr Rep max() noexcept { return numeric_limits<Rep>::max(); }
};

template<class T> struct is_clock: bool_constant < requires {
    typename T::rep;
    typename T::period;
    typename T::duration;
    typename T::time_point;
    T::is_steady;
    T::now();
}>{};
template<class T> constexpr bool is_clock_v = is_clock<T>::value;

template<class Rep, class Period = ratio<1>> class duration;

template<class ToDuration, class Rep, class Period>
requires __is_specialization_of_v<duration, ToDuration>
constexpr ToDuration duration_cast(duration<Rep, Period> const& d);

template<class Rep, class Period> class duration {
public:
    using rep    = Rep;
    using period = Period::type;

private:
    static_assert(same_as<Rep, remove_cv_t<Rep>> && !__is_specialization_of_v<duration, Rep>);
    static_assert(__is_ratio_v<Period>);
    static_assert(Period::num > 0, "Period must be positive");
    rep rep_;

public:
    // [time.duration.cons], construct/copy/destroy
    constexpr duration() = default;

    template<class Rep2>
    requires is_convertible_v<Rep2 const&, rep>
          && (treat_as_floating_point_v<rep>
              || !treat_as_floating_point_v<Rep2>)constexpr explicit duration(Rep2 const& r)
        : rep_(r) {}

    template<class Rep2, class Period2>
    requires is_convertible_v<Rep2 const&, rep>
          && requires { typename ratio_divide<typename Period2::type, period>; }
          && (treat_as_floating_point_v<rep>
              || (ratio_divide<Period2, period>::den == 1 && !treat_as_floating_point_v<Rep2>))
    constexpr duration(duration<Rep2, Period2> const& d)
        : rep_(duration_cast<duration>(d).count()) {}

    ~duration()                          = default;
    duration(duration const&)            = default;
    duration& operator=(duration const&) = default;

    // [time.duration.observer], observer
    constexpr rep count() const { return rep_; }

    // [time.duration.arithmetic], arithmetic
    constexpr common_type_t<duration> operator+() const { return common_type_t<duration>(*this); }
    constexpr common_type_t<duration> operator-() const { return common_type_t<duration>(-rep_); }
    constexpr duration& operator++() {
        ++rep_;
        return *this;
    }
    constexpr duration operator++(int) {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr duration& operator--() {
        --rep_;
        return *this;
    }
    constexpr duration operator--(int) {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr duration& operator+=(duration const& d) {
        rep_ += d.count();
        return *this;
    }
    constexpr duration& operator-=(duration const& d) {
        rep_ -= d.count();
        return *this;
    }

    constexpr duration& operator*=(rep const& rhs) {
        rep_ *= rhs;
        return *this;
    }
    constexpr duration& operator/=(rep const& rhs) {
        rep_ /= rhs;
        return *this;
    }
    constexpr duration& operator%=(rep const& rhs) {
        rep_ %= rhs;
        return *this;
    }
    constexpr duration& operator%=(duration const& rhs) {
        rep_ %= rhs.count();
        return *this;
    }

    // [time.duration.special], special values
    static constexpr duration zero() noexcept { return duration(duration_values<Rep>::zero()); }
    static constexpr duration min() noexcept { return duration(duration_values<Rep>::min()); }
    static constexpr duration max() noexcept { return duration(duration_values<Rep>::max()); }
};

}  // namespace std::chrono

namespace std {
template<class Rep1, class Period1, class Rep2, class Period2>
struct common_type<chrono::duration<Rep1, Period1>, chrono::duration<Rep2, Period2>> {
    using type = chrono::duration<
        common_type_t<Rep1, Rep2>,
        ratio<gcd(Period1::num, Period2::num), lcm(Period1::den, Period2::den)>>;
};
}  // namespace std

namespace std::chrono {

template<class Rep1, class Period1, class Rep2, class Period2>
constexpr auto operator+(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CD = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>;
    return CD(CD(lhs).count() + CD(rhs).count());
}

template<class Rep1, class Period1, class Rep2, class Period2>
constexpr auto operator-(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CD = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>;
    return CD(CD(lhs).count() - CD(rhs).count());
}

template<class Rep1, class Period, class Rep2>
requires is_convertible_v<Rep2 const&, common_type_t<Rep1, Rep2>>
constexpr auto operator*(duration<Rep1, Period> const& d, Rep2 const& s) {
    using CD = duration<common_type_t<Rep1, Rep2>, Period>;
    return CD(CD(d).count() * s);
}

template<class Rep1, class Rep2, class Period>
requires is_convertible_v<Rep1 const&, common_type_t<Rep1, Rep2>>
constexpr duration<common_type_t<Rep1, Rep2>, Period>
operator*(Rep1 const& s, duration<Rep2, Period> const& d) {
    return d * s;
}

template<class Rep1, class Period, class Rep2>
requires is_convertible_v<Rep2 const&, common_type_t<Rep1, Rep2>>
      && (!__is_specialization_of_v<duration, Rep2>)constexpr auto
operator/(duration<Rep1, Period> const& d, Rep2 const& s) {
    using CD = duration<common_type_t<Rep1, Rep2>, Period>;
    return CD(CD(d).count() / s);
}

template<class Rep1, class Period1, class Rep2, class Period2>
constexpr common_type_t<Rep1, Rep2>
operator/(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CD = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>;
    return CD(lhs).count() / CD(rhs).count();
}

template<class Rep1, class Period, class Rep2>
requires is_convertible_v<Rep2 const&, common_type_t<Rep1, Rep2>>
      && (!__is_specialization_of_v<duration, Rep2>)constexpr auto
operator%(duration<Rep1, Period> const& d, Rep2 const& s) {
    using CD = duration<common_type_t<Rep1, Rep2>, Period>;
    return CD(CD(d).count() % s);
}

template<class Rep1, class Period1, class Rep2, class Period2>
constexpr auto operator%(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CD = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>;
    return CD(CD(lhs).count() % CD(rhs).count());
}

template<class Rep1, class Period1, class Rep2, class Period2>
constexpr bool operator==(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CT = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>;
    return CT(lhs).count() == CT(rhs).count();
}

template<
    class Rep1, class Period1, class Rep2, class Period2,
    class CT = common_type_t<duration<Rep1, Period1>, duration<Rep2, Period2>>>
requires three_way_comparable<typename CT::rep>
constexpr auto operator<=>(duration<Rep1, Period1> const& lhs, duration<Rep2, Period2> const& rhs) {
    return CT(lhs).count() <=> CT(rhs).count();
}

template<class ToDuration, class Rep, class Period>
requires __is_specialization_of_v<duration, ToDuration>
constexpr ToDuration duration_cast(duration<Rep, Period> const& d) {
    using CF = ratio_divide<Period, typename ToDuration::period>;
    using CR = common_type_t<typename ToDuration::rep, Rep, intmax_t>;

    if constexpr (CF::num == 1 && CF::den == 1) {
        return ToDuration(static_cast<ToDuration::rep>(d.count()));
    } else if constexpr (CF::num != 1 && CF::den == 1) {
        return ToDuration(
            static_cast<ToDuration::rep>(static_cast<CR>(d.count()) * static_cast<CR>(CF::num))
        );
    } else if constexpr (CF::num == 1 && CF::den != 1) {
        return ToDuration(
            static_cast<ToDuration::rep>(static_cast<CR>(d.count()) / static_cast<CR>(CF::den))
        );
    } else {
        return ToDuration(
            static_cast<ToDuration::rep>(
                static_cast<CR>(d.count()) * static_cast<CR>(CF::num) / static_cast<CR>(CF::den)
            )
        );
    }
}

template<class ToDuration, class Rep, class Period>
requires __is_specialization_of_v<duration, ToDuration>
constexpr ToDuration floor(duration<Rep, Period> const& d) {
    ToDuration t = duration_cast<ToDuration>(d);
    if (t > d) { return t - ToDuration{1}; }
    return t;
}

template<class ToDuration, class Rep, class Period>
requires __is_specialization_of_v<duration, ToDuration>
constexpr ToDuration ceil(duration<Rep, Period> const& d) {
    ToDuration t = duration_cast<ToDuration>(d);
    if (t < d) { return t + ToDuration{1}; }
    return t;
}

template<class ToDuration, class Rep, class Period>
requires __is_specialization_of_v<duration, ToDuration>
      && (!treat_as_floating_point_v<typename ToDuration::rep>)constexpr ToDuration
round(duration<Rep, Period> const& d) {
    ToDuration t0 = floor<ToDuration>(d);
    ToDuration t1 = t0 + ToDuration{1};
    auto diff0    = d - t0;
    auto diff1    = t1 - d;

    if (diff0 == diff1) {
        if (t0.count() & 1) { return t1; }
        return t0;
    } else if (diff0 < diff1) {
        return t0;
    }
    return t1;
}

template<class Rep, class Period> requires numeric_limits<Rep>::is_signed
constexpr duration<Rep, Period> abs(duration<Rep, Period> d) {
    return d >= d.zero() ? d : -d;
}

using nanoseconds  = duration<int64_t, nano>;
using microseconds = duration<int64_t, micro>;
using milliseconds = duration<int64_t, milli>;
using seconds      = duration<int64_t>;
using minutes      = duration<int64_t, ratio<60>>;
using hours        = duration<int64_t, ratio<3600>>;
using days         = duration<int32_t, ratio<86400>>;
using weeks        = duration<int32_t, ratio<604800>>;
using months       = duration<int32_t, ratio<2629746>>;
using years        = duration<int32_t, ratio<31556952>>;

// [time.point], class template time_point
template<class Clock, class Duration = typename Clock::duration> class time_point;

template<class Clock, class Duration> class time_point {
    static_assert(__is_specialization_of_v<duration, Duration>);

public:
    using clock    = Clock;
    using duration = Duration;
    using rep      = duration::rep;
    using period   = duration::period;

private:
    duration d_;

public:
    // [time.point.cons], construct
    constexpr time_point(): d_(duration::zero()) {}             // has value epoch
    constexpr explicit time_point(duration const& d): d_(d) {}  // same as time_point() + d
    template<class Duration2> requires is_convertible_v<Duration2, Duration>
    constexpr time_point(time_point<clock, Duration2> const& t): d_(t.time_since_epoch()) {}

    // [time.point.observer], observer
    constexpr duration time_since_epoch() const { return d_; }

    // [time.point.arithmetic], arithmetic
    constexpr time_point& operator++() {
        ++d_;
        return *this;
    }
    constexpr time_point operator++(int) {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr time_point& operator--() {
        --d_;
        return *this;
    }
    constexpr time_point operator--(int) {
        auto tmp = *this;
        --*this;
        return tmp;
    }
    constexpr time_point& operator+=(duration const& d) {
        d_ += d;
        return *this;
    }
    constexpr time_point& operator-=(duration const& d) {
        d_ -= d;
        return *this;
    }

    // [time.point.special], special values
    static constexpr time_point min() noexcept { return time_point{duration::min()}; }
    static constexpr time_point max() noexcept { return time_point{duration::max()}; }
};

template<class Clock, class Duration1, class Rep2, class Period2>
constexpr auto
operator+(time_point<Clock, Duration1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CT = time_point<Clock, common_type_t<Duration1, duration<Rep2, Period2>>>;
    return CT(lhs.time_since_epoch() + rhs);
}

template<class Rep1, class Period1, class Clock, class Duration2>
constexpr time_point<Clock, common_type_t<duration<Rep1, Period1>, Duration2>>
operator+(duration<Rep1, Period1> const& lhs, time_point<Clock, Duration2> const& rhs) {
    return rhs + lhs;
}

template<class Clock, class Duration1, class Rep2, class Period2>
constexpr auto
operator-(time_point<Clock, Duration1> const& lhs, duration<Rep2, Period2> const& rhs) {
    using CT = time_point<Clock, common_type_t<Duration1, duration<Rep2, Period2>>>;
    return CT(lhs.time_since_epoch() - rhs);
}

template<class Clock, class Duration1, class Duration2>
constexpr common_type_t<Duration1, Duration2>
operator-(time_point<Clock, Duration1> const& lhs, time_point<Clock, Duration2> const& rhs) {
    return lhs.time_since_epoch() - rhs.time_since_epoch();
}

template<class Clock, class Duration1, class Duration2>
constexpr bool
operator==(time_point<Clock, Duration1> const& lhs, time_point<Clock, Duration2> const& rhs) {
    return lhs.time_since_epoch() == rhs.time_since_epoch();
}

template<class Clock, class Duration1, three_way_comparable_with<Duration1> Duration2>
constexpr auto
operator<=>(time_point<Clock, Duration1> const& lhs, time_point<Clock, Duration2> const& rhs) {
    return lhs.time_since_epoch() <=> rhs.time_since_epoch();
}

template<class ToDuration, class Clock, class Duration>
requires __is_specialization_of_v<duration, ToDuration>
constexpr time_point<Clock, ToDuration> time_point_cast(time_point<Clock, Duration> const& t) {
    return time_point<Clock, ToDuration>(duration_cast<ToDuration>(t.time_since_epoch()));
}

template<class ToDuration, class Clock, class Duration>
requires __is_specialization_of_v<duration, ToDuration>
constexpr time_point<Clock, ToDuration> floor(time_point<Clock, Duration> const& tp) {
    return time_point<Clock, ToDuration>(floor<ToDuration>(tp.time_since_epoch()));
}

template<class ToDuration, class Clock, class Duration>
requires __is_specialization_of_v<duration, ToDuration>
constexpr time_point<Clock, ToDuration> ceil(time_point<Clock, Duration> const& tp) {
    return time_point<Clock, ToDuration>(ceil<ToDuration>(tp.time_since_epoch()));
}

template<class ToDuration, class Clock, class Duration>
requires __is_specialization_of_v<duration, ToDuration>
      && (!treat_as_floating_point_v<typename ToDuration::rep>)
constexpr time_point<Clock, ToDuration> round(time_point<Clock, Duration> const& tp) {
    return time_point<Clock, ToDuration>(round<ToDuration>(tp.time_since_epoch()));
}

class system_clock;
class steady_clock;
using high_precision_clock = steady_clock;

template<class Duration> using sys_time = time_point<system_clock, Duration>;
using sys_seconds                       = sys_time<seconds>;
using sys_days                          = sys_time<days>;

struct local_t {};
template<class Duration> using local_time = time_point<local_t, Duration>;
using local_seconds                       = local_time<seconds>;
using local_days                          = local_time<days>;

template<class Duration> class hh_mm_ss {
    static consteval unsigned __compute_fractional_width() noexcept {
        auto den       = Duration::period::den;
        unsigned twos  = 0;
        unsigned fives = 0;

        while (den % 2 == 0) {
            den /= 2;
            ++twos;
        }
        while (den % 5 == 0) {
            den /= 5;
            ++fives;
        }

        if (den != 1) {
            // Contains prime factors other than 2 or 5 (non-terminating decimal)
            return 6;
        }
        unsigned width = twos > fives ? twos : fives;
        return width <= 18 ? width : 6;
    }
    static consteval long long __pow10(unsigned n) noexcept {
        long long res = 1;
        while (n-- > 0) res *= 10;
        return res;
    }

    static_assert(__is_specialization_of_v<duration, Duration>);

public:
    static constexpr unsigned fractional_width = __compute_fractional_width();
    using precision                            = duration<
        common_type_t<typename Duration::rep, seconds::rep>, ratio<1, __pow10(fractional_width)>>;

    constexpr hh_mm_ss() noexcept: hh_mm_ss{Duration::zero()} {}
    constexpr explicit hh_mm_ss(Duration d) {
        is_neg_ = d < Duration::zero();
        h_      = duration_cast<chrono::hours>(abs(d));
        m_      = duration_cast<chrono::minutes>(abs(d) - h_);
        s_      = duration_cast<chrono::seconds>(abs(d) - h_ - m_);

        if constexpr (treat_as_floating_point_v<typename precision::rep>) {
            ss_ = abs(d) - h_ - m_ - s_;
        } else {
            ss_ = duration_cast<precision>(abs(d) - h_ - m_ - s_);
        }
    }

    constexpr bool is_negative() const noexcept { return is_neg_; }
    constexpr chrono::hours hours() const noexcept { return h_; }
    constexpr chrono::minutes minutes() const noexcept { return m_; }
    constexpr chrono::seconds seconds() const noexcept { return s_; }
    constexpr precision subseconds() const noexcept { return ss_; }

    constexpr explicit operator precision() const noexcept { return to_duration(); }
    constexpr precision to_duration() const noexcept {
        auto tmp = h_ + m_ + s_ + ss_;
        return is_neg_ ? -tmp : tmp;
    }

private:
    bool is_neg_;
    chrono::hours h_;
    chrono::minutes m_;
    chrono::seconds s_;
    precision ss_;
};

constexpr bool is_am(hours const& h) noexcept {
    return hours(0) <= h && h <= hours(11);
}
constexpr bool is_pm(hours const& h) noexcept {
    return hours(12) <= h && h <= hours(23);
}
constexpr hours make12(hours const& h) noexcept {
    if (h == hours(0)) return hours(1);
    if (h > hours(12)) return h - hours(12);
    return h;
}
constexpr hours make24(hours const& h, bool is_pm) noexcept {
    if (is_pm) { return h == hours{12} ? h : h + hours{12}; }
    return h == hours{12} ? hours{0} : h;
}

}  // namespace std::chrono

namespace std::inline literals::inline chrono_literals {

consteval chrono::hours operator""h(unsigned long long v) noexcept {
    return chrono::hours(v);
}
consteval chrono::duration<double, ratio<3600, 1>> operator""h(long double v) {
    return chrono::duration<double, ratio<3600, 1>>(v);
}

consteval chrono::minutes operator""min(unsigned long long v) {
    return chrono::minutes(v);
}
consteval chrono::duration<double, ratio<60, 1>> operator""min(long double v) {
    return chrono::duration<double, ratio<60, 1>>(v);
}

consteval chrono::seconds operator""s(unsigned long long v) {
    return chrono::seconds(v);
}
consteval chrono::duration<double> operator""s(long double v) {
    return chrono::duration<double>(v);
}

consteval chrono::milliseconds operator""ms(unsigned long long v) {
    return chrono::milliseconds(v);
}
consteval chrono::duration<double, milli> operator""ms(long double v) {
    return chrono::duration<double, milli>(v);
}

consteval chrono::microseconds operator""us(unsigned long long v) {
    return chrono::microseconds(v);
}
consteval chrono::duration<double, micro> operator""us(long double v) {
    return chrono::duration<double, micro>(v);
}

consteval chrono::nanoseconds operator""ns(unsigned long long v) {
    return chrono::nanoseconds(v);
}
consteval chrono::duration<double, nano> operator""ns(long double v) {
    return chrono::duration<double, nano>(v);
}

}  // namespace std::inline literals::inline chrono_literals
