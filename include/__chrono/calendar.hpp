#pragma once

#include <__chrono/core.hpp>
#include <cassert>
#include <cstdint>
#include <utility>

namespace std::chrono {
struct last_spec {
    explicit last_spec() = default;
};
inline constexpr last_spec last;

class day {
    unsigned char d_;

public:
    day() = default;
    constexpr explicit day(unsigned d) noexcept: d_(d) {}

    constexpr day& operator++() noexcept {
        ++d_;
        return *this;
    }
    constexpr day operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr day& operator--() noexcept {
        --d_;
        return *this;
    }
    constexpr day operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr day& operator+=(days const& d) noexcept {
        d_ += d.count();
        return *this;
    }
    constexpr day& operator-=(days const& d) noexcept {
        d_ -= d.count();
        return *this;
    }

    constexpr explicit operator unsigned() const noexcept { return d_; }
    constexpr bool ok() const noexcept { return 1 <= d_ && d_ <= 31; }
};

constexpr bool operator==(day const& x, day const& y) noexcept {
    return unsigned(x) == unsigned(y);
}
constexpr strong_ordering operator<=>(day const& x, day const& y) noexcept {
    return unsigned(x) <=> unsigned(y);
}

constexpr day operator+(day const& x, days const& y) noexcept {
    return auto(x) += y;
}
constexpr day operator+(days const& x, day const& y) noexcept {
    return y + x;
}
constexpr day operator-(day const& x, days const& y) noexcept {
    return x + -y;
}
constexpr days operator-(day const& x, day const& y) noexcept {
    return days{int(unsigned(x)) - int(unsigned(y))};
}

class month {
    unsigned char m_;

public:
    month() = default;
    constexpr explicit month(unsigned m) noexcept: m_(m) {}

    constexpr month& operator++() noexcept {
        *this += months{1};
        return *this;
    }
    constexpr month operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr month& operator--() noexcept {
        *this -= months{1};
        return *this;
    }
    constexpr month operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr month& operator+=(months const& m) noexcept {
        auto n   = static_cast<long>(m_) + (m.count() - 1);
        auto rem = ((n % 12) + 12) % 12;
        m_       = static_cast<unsigned char>(rem + 1);
        return *this;
    }
    constexpr month& operator-=(months const& m) noexcept { return *this += -m; }

    constexpr explicit operator unsigned() const noexcept { return m_; }
    constexpr bool ok() const noexcept { return 1 <= m_ && m_ <= 12; }
};

constexpr bool operator==(month const& x, month const& y) noexcept {
    return unsigned(x) == unsigned(y);
}
constexpr strong_ordering operator<=>(month const& x, month const& y) noexcept {
    return unsigned(x) <=> unsigned(y);
}

constexpr month operator+(month const& x, months const& y) noexcept {
    return auto(x) += y;
}
constexpr month operator+(months const& x, month const& y) noexcept {
    return y + x;
}
constexpr month operator-(month const& x, months const& y) noexcept {
    return x + -y;
}
constexpr months operator-(month const& x, month const& y) noexcept {
    // Returns distance in [months{0}, months{11}] such that y + (x - y) == x
    auto const d = int(unsigned(x)) - int(unsigned(y));
    return months{d < 0 ? d + 12 : d};
}

inline constexpr month January{1};
inline constexpr month February{2};
inline constexpr month March{3};
inline constexpr month April{4};
inline constexpr month May{5};
inline constexpr month June{6};
inline constexpr month July{7};
inline constexpr month August{8};
inline constexpr month September{9};
inline constexpr month October{10};
inline constexpr month November{11};
inline constexpr month December{12};

class year {
    short y_;

public:
    year() = default;
    constexpr explicit year(int y) noexcept: y_(short(y)) {}

    constexpr year& operator++() noexcept {
        ++y_;
        return *this;
    }
    constexpr year operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr year& operator--() noexcept {
        --y_;
        return *this;
    }
    constexpr year operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr year& operator+=(years const& y) noexcept {
        y_ = static_cast<short>(int(y_) + y.count());
        return *this;
    }
    constexpr year& operator-=(years const& y) noexcept { return *this += -y; }

    constexpr year operator+() const noexcept { return *this; }
    constexpr year operator-() const noexcept { return year(-y_); }

    constexpr bool is_leap() const noexcept {
        return y_ % 4 == 0 && (y_ % 100 != 0 || y_ % 400 == 0);
    }

    constexpr explicit operator int() const noexcept { return y_; }
    constexpr bool ok() const noexcept { return min().y_ <= y_ && y_ <= max().y_; }

    static constexpr year min() noexcept { return year{-32767}; }
    static constexpr year max() noexcept { return year{32767}; }
};

constexpr bool operator==(year const& x, year const& y) noexcept {
    return int(x) == int(y);
}
constexpr strong_ordering operator<=>(year const& x, year const& y) noexcept {
    return int(x) <=> int(y);
}

constexpr year operator+(year const& x, years const& y) noexcept {
    return auto(x) += y;
}
constexpr year operator+(years const& x, year const& y) noexcept {
    return y + x;
}
constexpr year operator-(year const& x, years const& y) noexcept {
    return x + -y;
}
constexpr years operator-(year const& x, year const& y) noexcept {
    return years{int(x) - int(y)};
}

class weekday_indexed;
class weekday_last;

class weekday {
    unsigned char wd_;
    static constexpr auto __from_time(int z) noexcept {
        return static_cast<unsigned char>(z >= -4 ? (z + 4) % 7 : (z + 5) % 7 + 6);
    }

public:
    weekday() = default;
    constexpr explicit weekday(unsigned wd) noexcept: wd_(wd % 7) {}
    constexpr weekday(sys_days const& dp) noexcept
        : wd_(__from_time(dp.time_since_epoch().count())) {}
    constexpr explicit weekday(local_days const& dp) noexcept
        : wd_(__from_time(dp.time_since_epoch().count())) {}

    constexpr weekday& operator++() noexcept {
        *this += days(1);
        return *this;
    }
    constexpr weekday operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }
    constexpr weekday& operator--() noexcept {
        *this -= days(1);
        return *this;
    }
    constexpr weekday operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr weekday& operator+=(days const& d) noexcept {
        auto tmp = wd_ + d.count();
        wd_      = static_cast<unsigned char>(((tmp % 7) + 7) % 7);
        return *this;
    }
    constexpr weekday& operator-=(days const& d) noexcept { return *this += -d; }

    constexpr unsigned c_encoding() const noexcept { return wd_; }
    constexpr unsigned iso_encoding() const noexcept { return wd_ == 0u ? 7u : wd_; }
    constexpr bool ok() const noexcept { return wd_ <= 6; }

    constexpr weekday_indexed operator[](unsigned index) const noexcept;
    constexpr weekday_last operator[](last_spec) const noexcept;
};

constexpr bool operator==(weekday const& x, weekday const& y) noexcept {
    return x.c_encoding() == y.c_encoding();
}

constexpr weekday operator+(weekday const& x, days const& y) noexcept {
    return auto(x) += y;
}
constexpr weekday operator+(days const& x, weekday const& y) noexcept {
    return y + x;
}
constexpr weekday operator-(weekday const& x, days const& y) noexcept {
    return x + -y;
}
constexpr days operator-(weekday const& x, weekday const& y) noexcept {
    auto const wdu = static_cast<int>(x.c_encoding()) - static_cast<int>(y.c_encoding());
    auto const wk  = (wdu >= 0 ? wdu : wdu - 6) / 7;
    return days{wdu - wk * 7};
}

inline constexpr weekday Sunday{0};
inline constexpr weekday Monday{1};
inline constexpr weekday Tuesday{2};
inline constexpr weekday Wednesday{3};
inline constexpr weekday Thursday{4};
inline constexpr weekday Friday{5};
inline constexpr weekday Saturday{6};

class weekday_indexed {
    chrono::weekday wd_;
    unsigned char index_;

public:
    weekday_indexed() = default;
    constexpr weekday_indexed(chrono::weekday const& wd, unsigned index) noexcept
        : wd_(wd), index_(index) {}

    constexpr chrono::weekday weekday() const noexcept { return wd_; }
    constexpr unsigned index() const noexcept { return index_; }
    constexpr bool ok() const noexcept { return wd_.ok() && 1 <= index_ && index_ <= 5; }
};

constexpr bool operator==(weekday_indexed const& x, weekday_indexed const& y) noexcept {
    return x.weekday() == y.weekday() && x.index() == y.index();
}

class weekday_last {
    chrono::weekday wd_;

public:
    constexpr explicit weekday_last(chrono::weekday const& wd) noexcept: wd_(wd) {}

    constexpr chrono::weekday weekday() const noexcept { return wd_; }
    constexpr bool ok() const noexcept { return wd_.ok(); }
};

constexpr bool operator==(weekday_last const& x, weekday_last const& y) noexcept {
    return x.weekday() == y.weekday();
}

constexpr weekday_indexed weekday::operator[](unsigned index) const noexcept {
    return {*this, index};
}
constexpr weekday_last weekday::operator[](last_spec) const noexcept {
    return weekday_last(*this);
}

static constexpr unsigned char __days_in_month[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

class month_day {
    chrono::month m_;
    chrono::day d_;

public:
    month_day() = default;
    constexpr month_day(chrono::month const& m, chrono::day const& d) noexcept: m_(m), d_(d) {}

    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::day day() const noexcept { return d_; }
    constexpr bool ok() const noexcept {

        if (!m_.ok() || chrono::day(1) > d_) return false;
        return __days_in_month[unsigned(m_) - 1] <= unsigned(d_);
    }
};
constexpr bool operator==(month_day const& x, month_day const& y) noexcept {
    return x.month() == y.month() && x.day() == y.day();
}
constexpr strong_ordering operator<=>(month_day const& x, month_day const& y) noexcept {
    if (auto c = x.month() <=> y.month(); c != 0) return c;
    return x.day() <=> y.day();
}

class month_day_last {
    chrono::month m_;

public:
    constexpr explicit month_day_last(chrono::month const& m) noexcept: m_(m) {}

    constexpr chrono::month month() const noexcept { return m_; }
    constexpr bool ok() const noexcept { return m_.ok(); }
};

constexpr bool operator==(month_day_last const& x, month_day_last const& y) noexcept {
    return x.month() == y.month();
}
constexpr strong_ordering operator<=>(month_day_last const& x, month_day_last const& y) noexcept {
    return x.month() <=> y.month();
}

class month_weekday {
    chrono::month m_;
    chrono::weekday_indexed wdi_;

public:
    constexpr month_weekday(chrono::month const& m, chrono::weekday_indexed const& wdi) noexcept
        : m_(m), wdi_(wdi) {}

    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::weekday_indexed weekday_indexed() const noexcept { return wdi_; }
    constexpr bool ok() const noexcept { return m_.ok() && wdi_.ok(); }
};

constexpr bool operator==(month_weekday const& x, month_weekday const& y) noexcept {
    return x.month() == y.month() && x.weekday_indexed() == y.weekday_indexed();
}

class month_weekday_last {
    chrono::month m_;
    chrono::weekday_last wdl_;

public:
    constexpr month_weekday_last(chrono::month const& m, chrono::weekday_last const& wdl) noexcept
        : m_(m), wdl_(wdl) {}

    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::weekday_last weekday_last() const noexcept { return wdl_; }
    constexpr bool ok() const noexcept { return m_.ok() && wdl_.ok(); }
};

constexpr bool operator==(month_weekday_last const& x, month_weekday_last const& y) noexcept {
    return x.month() == y.month() && x.weekday_last() == y.weekday_last();
}

class year_month {
    chrono::year y_;
    chrono::month m_;

public:
    year_month() = default;
    constexpr year_month(chrono::year const& y, chrono::month const& m) noexcept: y_(y), m_(m) {}

    constexpr chrono::year year() const noexcept { return y_; }
    constexpr chrono::month month() const noexcept { return m_; }

    constexpr year_month& operator+=(months const& dm) noexcept {
        auto const d   = static_cast<months::rep>(unsigned(m_)) - 1 + dm.count();
        auto const dy  = (d >= 0 ? d : d - 11) / 12;
        y_            += years{dy};
        m_             = chrono::month{static_cast<unsigned>(d - dy * 12 + 1)};
        return *this;
    }
    constexpr year_month& operator-=(months const& dm) noexcept { return *this += -dm; }

    constexpr year_month& operator+=(years const& dy) noexcept {
        y_ += dy;
        return *this;
    }
    constexpr year_month& operator-=(years const& dy) noexcept {
        y_ -= dy;
        return *this;
    }

    constexpr bool ok() const noexcept { return y_.ok() && m_.ok(); }
};

constexpr bool operator==(year_month const& x, year_month const& y) noexcept {
    return x.year() == y.year() && x.month() == y.month();
}
constexpr strong_ordering operator<=>(year_month const& x, year_month const& y) noexcept {
    if (auto const c = x.year() <=> y.year(); c != 0) return c;
    return x.month() <=> y.month();
}

constexpr year_month operator+(year_month const& ym, months const& dm) noexcept {
    return auto(ym) += dm;
}
constexpr year_month operator+(months const& dm, year_month const& ym) noexcept {
    return ym + dm;
}
constexpr year_month operator-(year_month const& ym, months const& dm) noexcept {
    return ym + -dm;
}
constexpr months operator-(year_month const& x, year_month const& y) noexcept {
    return (x.year() - y.year()) + months{int(unsigned(x.month())) - int(unsigned(y.month()))};
}

constexpr year_month operator+(year_month const& ym, years const& dy) noexcept {
    return auto(ym) += dy;
}
constexpr year_month operator+(years const& dy, year_month const& ym) noexcept {
    return ym + dy;
}
constexpr year_month operator-(year_month const& ym, years const& dy) noexcept {
    return ym + -dy;
}

class year_month_day_last {
    chrono::year y_;
    chrono::month_day_last mdl_;

public:
    constexpr year_month_day_last(chrono::year const& y, chrono::month_day_last const& mdl) noexcept
        : y_(y), mdl_(mdl) {}

    constexpr year_month_day_last& operator+=(months const& m) noexcept {
        auto ym = year_month(year(), month()) + m;
        y_      = ym.year();
        mdl_    = chrono::month_day_last(month());
        return *this;
    }
    constexpr year_month_day_last& operator-=(months const& m) noexcept { return *this += -m; }
    constexpr year_month_day_last& operator+=(years const& y) noexcept {
        y_ += y;
        return *this;
    }
    constexpr year_month_day_last& operator-=(years const& y) noexcept { return *this += -y; }

    constexpr chrono::year year() const noexcept { return y_; }
    constexpr chrono::month month() const noexcept { return mdl_.month(); }
    constexpr chrono::month_day_last month_day_last() const noexcept { return mdl_; }
    constexpr chrono::day day() const noexcept {
        if (month() == February) return chrono::day(y_.is_leap() ? 29 : 28);
        return chrono::day(__days_in_month[unsigned(month()) - 1] % 12);
    }

    constexpr operator sys_days() const noexcept;  // TODO implement
    constexpr explicit operator local_days() const noexcept {
        return local_days(sys_days(*this).time_since_epoch());
    }
    constexpr bool ok() const noexcept { return y_.ok() && mdl_.ok(); }
};

constexpr bool operator==(year_month_day_last const& x, year_month_day_last const& y) noexcept {
    return x.year() == y.year() && x.month_day_last() == y.month_day_last();
}
constexpr strong_ordering
operator<=>(year_month_day_last const& x, year_month_day_last const& y) noexcept {
    if (auto c = x.year() <=> y.year(); c != 0) return c;
    return x.month_day_last() <=> y.month_day_last();
}

constexpr year_month_day_last
operator+(year_month_day_last const& ymdl, months const& dm) noexcept {
    return auto(ymdl) += dm;
}
constexpr year_month_day_last
operator+(months const& dm, year_month_day_last const& ymdl) noexcept {
    return ymdl + dm;
}
constexpr year_month_day_last operator+(year_month_day_last const& ymdl, years const& dy) noexcept {
    return auto(ymdl) += dy;
}
constexpr year_month_day_last operator+(years const& dy, year_month_day_last const& ymdl) noexcept {
    return ymdl + dy;
}
constexpr year_month_day_last
operator-(year_month_day_last const& ymdl, months const& dm) noexcept {
    return ymdl + -dm;
}
constexpr year_month_day_last operator-(year_month_day_last const& ymdl, years const& dy) noexcept {
    return ymdl + -dy;
}

class year_month_day {
    chrono::year y_;
    chrono::month m_;
    chrono::day d_;

public:
    year_month_day() = default;

    constexpr year_month_day(
        chrono::year const& y, chrono::month const& m, chrono::day const& d
    ) noexcept
        : y_(y), m_(m), d_(d) {}

    constexpr year_month_day(year_month_day_last const& ymdl) noexcept
        : y_(ymdl.year()), m_(ymdl.month()), d_(ymdl.day()) {}

    constexpr year_month_day(sys_days const& dp) noexcept {
        int const z        = dp.time_since_epoch().count() + 719468;
        int const era      = (z >= 0 ? z : z - 146096) / 146097;
        unsigned const doe = static_cast<unsigned>(z - era * 146097);                // [0, 146096]
        unsigned const yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;  // [0, 399]
        int const y        = static_cast<int>(yoe) + era * 400;
        unsigned const doy = doe - (365 * yoe + yoe / 4 - yoe / 100);  // [0, 365]
        unsigned const mp  = (5 * doy + 2) / 153;                      // [0, 11]
        unsigned const d   = doy - (153 * mp + 2) / 5 + 1;             // [1, 31]
        unsigned const m   = mp < 10 ? mp + 3 : mp - 9;                // [1, 12]

        y_ = chrono::year{y + (m <= 2)};
        m_ = chrono::month{m};
        d_ = chrono::day{d};
    }

    constexpr explicit year_month_day(local_days const& dp) noexcept
        : year_month_day(sys_days(dp.time_since_epoch())) {}

    constexpr year_month_day& operator+=(months const& m) noexcept {
        m_ += m;
        return *this;
    }
    constexpr year_month_day& operator-=(months const& m) noexcept { return *this += -m; }
    constexpr year_month_day& operator+=(years const& y) noexcept {
        y_ += y;
        return *this;
    }
    constexpr year_month_day& operator-=(years const& y) noexcept { return *this += -y; }

    constexpr chrono::year year() const noexcept { return y_; }
    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::day day() const noexcept { return d_; }

    constexpr operator sys_days() const noexcept {
        // days_from_civil
        int y      = int(y_);
        unsigned m = unsigned(m_);
        unsigned d = unsigned(d_);

        y                  -= m <= 2;
        int const era       = (y >= 0 ? y : y - 399) / 400;
        unsigned const yoe  = static_cast<unsigned>(y - era * 400);             // [0, 399]
        unsigned const doy  = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;  // [0, 365]
        unsigned const doe  = yoe * 365 + yoe / 4 - yoe / 100 + doy;            // [0, 146096]
        return sys_days{days{era * 146097 + static_cast<int>(doe) - 719468}};
    }
    constexpr explicit operator local_days() const noexcept {
        return local_days(sys_days(*this).time_since_epoch());
    }

    constexpr bool ok() const noexcept {
        return y_.ok() && m_.ok() && d_.ok()
            && d_ <= year_month_day_last(y_, month_day_last(m_)).day();
    }
};

constexpr bool operator==(year_month_day const& x, year_month_day const& y) noexcept {
    return x.year() == y.year() && x.month() == y.month() && x.day() == y.day();
}
constexpr strong_ordering operator<=>(year_month_day const& x, year_month_day const& y) noexcept {
    if (auto c = x.year() <=> y.year(); c != 0) return c;
    if (auto c = x.month() <=> y.month(); c != 0) return c;
    return x.day() <=> y.day();
}

constexpr year_month_day operator+(year_month_day const& ymd, months const& dm) noexcept {
    return auto(ymd) += dm;
}
constexpr year_month_day operator+(months const& dm, year_month_day const& ymd) noexcept {
    return ymd + dm;
}
constexpr year_month_day operator+(year_month_day const& ymd, years const& dy) noexcept {
    return auto(ymd) += dy;
}
constexpr year_month_day operator+(years const& dy, year_month_day const& ymd) noexcept {
    return ymd + dy;
}
constexpr year_month_day operator-(year_month_day const& ymd, months const& dm) noexcept {
    return ymd + -dm;
}
constexpr year_month_day operator-(year_month_day const& ymd, years const& dy) noexcept {
    return ymd + -dy;
}

constexpr year_month_day_last::operator sys_days() const noexcept {
    return sys_days(year_month_day(year(), month(), day()));
}

class year_month_weekday {
    chrono::year y_;
    chrono::month m_;
    chrono::weekday_indexed wdi_;

public:
    year_month_weekday() = default;

    constexpr year_month_weekday(
        chrono::year const& y, chrono::month const& m, chrono::weekday_indexed const& wdi
    ) noexcept
        : y_(y), m_(m), wdi_(wdi) {}

    constexpr year_month_weekday(sys_days const& dp) noexcept {
        auto const ymd = year_month_day{dp};
        y_             = ymd.year();
        m_             = ymd.month();
        wdi_           = chrono::weekday{dp}[(unsigned(ymd.day()) - 1) / 7 + 1];
    }

    constexpr explicit year_month_weekday(local_days const& dp) noexcept
        : year_month_weekday(sys_days(dp.time_since_epoch())) {}

    constexpr year_month_weekday& operator+=(months const& m) noexcept {
        auto ym = year_month(year(), month()) + m;
        y_      = ym.year();
        m_      = ym.month();
        return *this;
    }
    constexpr year_month_weekday& operator-=(months const& m) noexcept { return *this += -m; }
    constexpr year_month_weekday& operator+=(years const& y) noexcept {
        y_ += y;
        return *this;
    }
    constexpr year_month_weekday& operator-=(years const& y) noexcept { return *this += -y; }

    constexpr chrono::year year() const noexcept { return y_; }
    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::weekday weekday() const noexcept { return wdi_.weekday(); }
    constexpr unsigned index() const noexcept { return wdi_.index(); }
    constexpr chrono::weekday_indexed weekday_indexed() const noexcept { return wdi_; }

    constexpr operator sys_days() const noexcept {
        auto const first = sys_days(year_month_day(year(), month(), chrono::day(1)));
        return first + (weekday() - chrono::weekday{first})
             + days(static_cast<int>(index()) - 1) * 7;
    }

    constexpr explicit operator local_days() const noexcept {
        return local_days(sys_days(*this).time_since_epoch());
    }
    constexpr bool ok() const noexcept {
        if (!y_.ok() || !m_.ok() || !wdi_.ok()) return false;
        if (wdi_.index() <= 4) { return true; }
        auto const first = sys_days{
            year_month_day{y_, m_, chrono::day{1}}
        };
        auto const d = 1u + static_cast<unsigned>((weekday() - chrono::weekday{first}).count())
                     + (wdi_.index() - 1) * 7;
        return d <= unsigned(year_month_day_last{y_, month_day_last{m_}}.day());
    }
};

constexpr bool operator==(year_month_weekday const& x, year_month_weekday const& y) noexcept {
    return x.year() == y.year() && x.month() == y.month()
        && x.weekday_indexed() == y.weekday_indexed();
}

constexpr year_month_weekday operator+(year_month_weekday const& ymwd, months const& dm) noexcept {
    return auto(ymwd) + dm;
}
constexpr year_month_weekday operator+(months const& dm, year_month_weekday const& ymwd) noexcept {
    return ymwd + dm;
}
constexpr year_month_weekday operator+(year_month_weekday const& ymwd, years const& dy) noexcept {
    return auto(ymwd) + dy;
}
constexpr year_month_weekday operator+(years const& dy, year_month_weekday const& ymwd) noexcept {
    return ymwd + dy;
}
constexpr year_month_weekday operator-(year_month_weekday const& ymwd, months const& dm) noexcept {
    return ymwd + -dm;
}
constexpr year_month_weekday operator-(year_month_weekday const& ymwd, years const& dy) noexcept {
    return ymwd + -dy;
}

// [time.cal.ymwdlast], class year_month_weekday_last
class year_month_weekday_last {
    chrono::year y_;
    chrono::month m_;
    chrono::weekday_last wdl_;

public:
    constexpr year_month_weekday_last(
        chrono::year const& y, chrono::month const& m, chrono::weekday_last const& wdl
    ) noexcept
        : y_(y), m_(m), wdl_(wdl) {}

    constexpr year_month_weekday_last& operator+=(months const& m) noexcept {
        auto ym = year_month(year(), month()) + m;
        y_      = ym.year();
        m_      = ym.month();
        return *this;
    }
    constexpr year_month_weekday_last& operator-=(months const& m) noexcept { return *this += -m; }
    constexpr year_month_weekday_last& operator+=(years const& y) noexcept {
        y_ += y;
        return *this;
    }
    constexpr year_month_weekday_last& operator-=(years const& y) noexcept { return *this += -y; }

    constexpr chrono::year year() const noexcept { return y_; }
    constexpr chrono::month month() const noexcept { return m_; }
    constexpr chrono::weekday weekday() const noexcept { return wdl_.weekday(); }
    constexpr chrono::weekday_last weekday_last() const noexcept { return wdl_; }

    constexpr operator sys_days() const noexcept {
        auto const last = sys_days{
            year_month_day_last{y_, month_day_last{m_}}
        };
        return last - (chrono::weekday{last} - weekday());
    }

    constexpr explicit operator local_days() const noexcept {
        return local_days(sys_days(*this).time_since_epoch());
    }
    constexpr bool ok() const noexcept { return y_.ok() && m_.ok() && wdl_.ok(); }
};

constexpr bool
operator==(year_month_weekday_last const& x, year_month_weekday_last const& y) noexcept {
    return x.year() == y.year() && x.month() == y.month() && x.weekday_last() == y.weekday_last();
}

constexpr year_month_weekday_last
operator+(year_month_weekday_last const& ymwdl, months const& dm) noexcept {
    return auto(ymwdl) += dm;
}
constexpr year_month_weekday_last
operator+(months const& dm, year_month_weekday_last const& ymwdl) noexcept {
    return ymwdl + dm;
}
constexpr year_month_weekday_last
operator+(year_month_weekday_last const& ymwdl, years const& dy) noexcept {
    return auto(ymwdl) += dy;
}
constexpr year_month_weekday_last
operator+(years const& dy, year_month_weekday_last const& ymwdl) noexcept {
    return ymwdl + dy;
}
constexpr year_month_weekday_last
operator-(year_month_weekday_last const& ymwdl, months const& dm) noexcept {
    return ymwdl + -dm;
}
constexpr year_month_weekday_last
operator-(year_month_weekday_last const& ymwdl, years const& dy) noexcept {
    return ymwdl + -dy;
}

// year_month
constexpr year_month operator/(year const& y, month const& m) noexcept {
    return {y, m};
}
constexpr year_month operator/(year const& y, int m) noexcept {
    return y / month(m);
}

// month_day
constexpr month_day operator/(month const& m, day const& d) noexcept {
    return {m, d};
}
constexpr month_day operator/(month const& m, int d) noexcept {
    return m / day(d);
}
constexpr month_day operator/(int m, day const& d) noexcept {
    return month(m) / d;
}
constexpr month_day operator/(day const& d, month const& m) noexcept {
    return m / d;
}
constexpr month_day operator/(day const& d, int m) noexcept {
    return month(m) / d;
}

// month_day_last
constexpr month_day_last operator/(month const& m, last_spec) noexcept {
    return month_day_last{m};
}
constexpr month_day_last operator/(int m, last_spec) noexcept {
    return month(m) / last_spec{};
}
constexpr month_day_last operator/(last_spec, month const& m) noexcept {
    return m / last_spec{};
}
constexpr month_day_last operator/(last_spec, int m) noexcept {
    return month(m) / last_spec{};
}

// month_weekday
constexpr month_weekday operator/(month const& m, weekday_indexed const& wdi) noexcept {
    return {m, wdi};
}
constexpr month_weekday operator/(int m, weekday_indexed const& wdi) noexcept {
    return month(m) / wdi;
}
constexpr month_weekday operator/(weekday_indexed const& wdi, month const& m) noexcept {
    return m / wdi;
}
constexpr month_weekday operator/(weekday_indexed const& wdi, int m) noexcept {
    return month(m) / wdi;
}

// month_weekday_last
constexpr month_weekday_last operator/(month const& m, weekday_last const& wdl) noexcept {
    return {m, wdl};
}
constexpr month_weekday_last operator/(int m, weekday_last const& wdl) noexcept {
    return month(m) / wdl;
}
constexpr month_weekday_last operator/(weekday_last const& wdl, month const& m) noexcept {
    return m / wdl;
}
constexpr month_weekday_last operator/(weekday_last const& wdl, int m) noexcept {
    return month(m) / wdl;
}

// year_month_day
constexpr year_month_day operator/(year_month const& ym, day const& d) noexcept {
    return {ym.year(), ym.month(), d};
}
constexpr year_month_day operator/(year_month const& ym, int d) noexcept {
    return ym / day(d);
}
constexpr year_month_day operator/(year const& y, month_day const& md) noexcept {
    return {y, md.month(), md.day()};
}
constexpr year_month_day operator/(int y, month_day const& md) noexcept {
    return year(y) / md;
}
constexpr year_month_day operator/(month_day const& md, year const& y) noexcept {
    return y / md;
}
constexpr year_month_day operator/(month_day const& md, int y) noexcept {
    return year(y) / md;
}

// year_month_day_last
constexpr year_month_day_last operator/(year_month const& ym, last_spec) noexcept {
    return {ym.year(), month_day_last{ym.month()}};
}
constexpr year_month_day_last operator/(year const& y, month_day_last const& mdl) noexcept {
    return {y, mdl};
}
constexpr year_month_day_last operator/(int y, month_day_last const& mdl) noexcept {
    return year(y) / mdl;
}
constexpr year_month_day_last operator/(month_day_last const& mdl, year const& y) noexcept {
    return y / mdl;
}
constexpr year_month_day_last operator/(month_day_last const& mdl, int y) noexcept {
    return year(y) / mdl;
}

// year_month_weekday
constexpr year_month_weekday operator/(year_month const& ym, weekday_indexed const& wdi) noexcept {
    return {ym.year(), ym.month(), wdi};
}
constexpr year_month_weekday operator/(year const& y, month_weekday const& mwd) noexcept {
    return {y, mwd.month(), mwd.weekday_indexed()};
}
constexpr year_month_weekday operator/(int y, month_weekday const& mwd) noexcept {
    return year(y) / mwd;
}
constexpr year_month_weekday operator/(month_weekday const& mwd, year const& y) noexcept {
    return y / mwd;
}
constexpr year_month_weekday operator/(month_weekday const& mwd, int y) noexcept {
    return year(y) / mwd;
}

// year_month_weekday_last
constexpr year_month_weekday_last
operator/(year_month const& ym, weekday_last const& wdl) noexcept {
    return {ym.year(), ym.month(), wdl};
}
constexpr year_month_weekday_last
operator/(year const& y, month_weekday_last const& mwdl) noexcept {
    return {y, mwdl.month(), mwdl.weekday_last()};
}
constexpr year_month_weekday_last operator/(int y, month_weekday_last const& mwdl) noexcept {
    return year(y) / mwdl;
}
constexpr year_month_weekday_last
operator/(month_weekday_last const& mwdl, year const& y) noexcept {
    return y / mwdl;
}
constexpr year_month_weekday_last operator/(month_weekday_last const& mwdl, int y) noexcept {
    return year(y) / mwdl;
}
}  // namespace std::chrono

namespace std::inline literals::inline chrono_literals {
consteval chrono::day operator""d(unsigned long long d) noexcept {
    return chrono::day{static_cast<unsigned>(d)};
}
consteval chrono::year operator""y(unsigned long long y) noexcept {
    return chrono::year(static_cast<int>(y));
}
}  // namespace std::inline literals::inline chrono_literals
