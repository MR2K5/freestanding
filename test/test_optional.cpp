#include <optional>
#include <utility>
#include "tests.hpp" // Your test framework header

namespace {

// Tracks constructor and destructor calls to verify lifetime correctness
struct LifetimeTracker {
    [[maybe_unused]] static inline int default_constructs = 0;
    static inline int value_constructs   = 0;
    static inline int copy_constructs    = 0;
    static inline int move_constructs    = 0;
    static inline int copy_assigns       = 0;
    [[maybe_unused]] static inline int move_assigns       = 0;
    static inline int destructions       = 0;

    static void reset_counts() noexcept {
        default_constructs = 0;
        value_constructs   = 0;
        copy_constructs    = 0;
        move_constructs    = 0;
        copy_assigns       = 0;
        move_assigns       = 0;
        destructions       = 0;
    }

    int value = 0;

    LifetimeTracker() noexcept : value(0) { ++default_constructs; }
    explicit LifetimeTracker(int v) noexcept : value(v) { ++value_constructs; }
    LifetimeTracker(LifetimeTracker const& o) noexcept : value(o.value) { ++copy_constructs; }
    LifetimeTracker(LifetimeTracker&& o) noexcept : value(o.value) { 
        ++move_constructs; 
        o.value = -1; 
    }

    LifetimeTracker& operator=(LifetimeTracker const& o) noexcept {
        value = o.value;
        ++copy_assigns;
        return *this;
    }

    LifetimeTracker& operator=(LifetimeTracker&& o) noexcept {
        value = o.value;
        o.value = -1;
        ++move_assigns;
        return *this;
    }

    ~LifetimeTracker() noexcept { ++destructions; }

    bool operator==(LifetimeTracker const& o) const noexcept { return value == o.value; }
    bool operator==(int v) const noexcept { return value == v; }
};

// Type that cannot be copied, only moved
struct MoveOnly {
    int value = 0;

    explicit MoveOnly(int v) noexcept : value(v) {}
    MoveOnly(MoveOnly const&) = delete;
    MoveOnly& operator=(MoveOnly const&) = delete;

    MoveOnly(MoveOnly&& o) noexcept : value(o.value) { o.value = -1; }
    MoveOnly& operator=(MoveOnly&& o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }
    ~MoveOnly() = default;

    bool operator==(int v) const noexcept { return value == v; }
};

struct Point2D {
    int x;
    int y;
    constexpr Point2D(int x_, int y_) noexcept : x(x_), y(y_) {}
};

TEST(Optional, DefaultConstructEmpty) {
    std::optional<int> opt;
    CHECK_EQ(opt.has_value(), false);
    CHECK_EQ(static_cast<bool>(opt), false);
}

TEST(Optional, NulloptConstructEmpty) {
    std::optional<int> opt(std::nullopt);
    CHECK_EQ(opt.has_value(), false);
    CHECK_EQ(static_cast<bool>(opt), false);
}

TEST(Optional, ValueConstruct) {
    std::optional<int> opt(42);
    CHECK_EQ(opt.has_value(), true);
    CHECK_EQ(*opt, 42);
}

TEST(Optional, InPlaceConstruct) {
    std::optional<Point2D> opt(std::in_place, 10, 20);
    CHECK_EQ(opt.has_value(), true);
    CHECK_EQ(opt->x, 10);
    CHECK_EQ(opt->y, 20);
}

TEST(Optional, LifetimeOnDestruction) {
    LifetimeTracker::reset_counts();
    {
        std::optional<LifetimeTracker> opt(std::in_place, 100);
        CHECK_EQ(LifetimeTracker::value_constructs, 1);
        CHECK_EQ(LifetimeTracker::destructions, 0);
    }
    // When opt goes out of scope, the payload must be destroyed exactly once
    CHECK_EQ(LifetimeTracker::destructions, 1);
}

TEST(Optional, EmptyDestructionDoesNotCallPayloadDestructor) {
    LifetimeTracker::reset_counts();
    {
        std::optional<LifetimeTracker> opt;
        CHECK_EQ(opt.has_value(), false);
    }
    CHECK_EQ(LifetimeTracker::destructions, 0);
}

TEST(Optional, CopyConstructEngaged) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> src(std::in_place, 77);

    std::optional<LifetimeTracker> dst(src);
    CHECK_EQ(dst.has_value(), true);
    CHECK_EQ(dst->value, 77);
    CHECK_EQ(LifetimeTracker::copy_constructs, 1);
}

TEST(Optional, CopyConstructDisengaged) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> src;

    std::optional<LifetimeTracker> dst(src);
    CHECK_EQ(dst.has_value(), false);
    CHECK_EQ(LifetimeTracker::copy_constructs, 0);
}

TEST(Optional, MoveConstructEngaged) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> src(std::in_place, 55);

    std::optional<LifetimeTracker> dst(std::move(src));
    CHECK_EQ(dst.has_value(), true);
    CHECK_EQ(dst->value, 55);
    CHECK_EQ(LifetimeTracker::move_constructs, 1);
}

TEST(Optional, MoveOnlyPayload) {
    std::optional<MoveOnly> opt(std::in_place, 123);
    CHECK_EQ(opt.has_value(), true);
    CHECK_EQ(opt->value, 123);

    std::optional<MoveOnly> moved(std::move(opt));
    CHECK_EQ(moved.has_value(), true);
    CHECK_EQ(moved->value, 123);
}

TEST(Optional, AssignFromNullopt) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> opt(std::in_place, 99);
    CHECK_EQ(LifetimeTracker::destructions, 0);

    opt = std::nullopt;
    CHECK_EQ(opt.has_value(), false);
    CHECK_EQ(LifetimeTracker::destructions, 1);
}

TEST(Optional, AssignValueToDisengaged) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> opt;

    opt = LifetimeTracker(12); // Move constructs new object into place
    CHECK_EQ(opt.has_value(), true);
    CHECK_EQ(opt->value, 12);
    CHECK_GE(LifetimeTracker::move_constructs, 1);
}

TEST(Optional, AssignValueToEngaged) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> opt(std::in_place, 1);

    LifetimeTracker replacement(2);
    opt = replacement; // Should call operator=, not destructor + placement-new

    CHECK_EQ(opt->value, 2);
    CHECK_EQ(LifetimeTracker::copy_assigns, 1);
    CHECK_EQ(LifetimeTracker::destructions, 0);
}

TEST(Optional, ResetMethod) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> opt(std::in_place, 42);

    opt.reset();
    CHECK_EQ(opt.has_value(), false);
    CHECK_EQ(LifetimeTracker::destructions, 1);

    // Calling reset() on an already empty optional should do nothing
    opt.reset();
    CHECK_EQ(opt.has_value(), false);
    CHECK_EQ(LifetimeTracker::destructions, 1);
}

TEST(Optional, EmplaceMethod) {
    LifetimeTracker::reset_counts();
    std::optional<LifetimeTracker> opt(std::in_place, 10);

    // emplace on an engaged optional must destroy old object and construct new in-place
    opt.emplace(20);
    CHECK_EQ(opt.has_value(), true);
    CHECK_EQ(opt->value, 20);
    CHECK_EQ(LifetimeTracker::destructions, 1);
    CHECK_EQ(LifetimeTracker::value_constructs, 2);
}

TEST(Optional, ValueOr) {
    std::optional<int> empty;
    std::optional<int> engaged(100);

    CHECK_EQ(empty.value_or(999), 999);
    CHECK_EQ(engaged.value_or(999), 100);
}

TEST(Optional, ArrowAndDerefOperators) {
    struct TestData {
        int a;
        int b;
    };

    std::optional<TestData> opt(std::in_place, 3, 7);
    CHECK_EQ((*opt).a, 3);
    CHECK_EQ(opt->b, 7);
}

TEST(Optional, ValueThrowsOnEmpty) {
    std::optional<int> empty;
    bool caught_bad_access = false;

    _TRY {
        (void)empty.value();
    }
    _CATCH(std::bad_optional_access const&) {
        caught_bad_access = true;
    }
    _CATCHALL {
        caught_bad_access = false;
    }

    CHECK_EQ(caught_bad_access, true);
}

TEST(Optional, ValueReturnsReferenceOnEngaged) {
    std::optional<int> opt(50);
    opt.value() = 60; // Returns lvalue reference
    CHECK_EQ(*opt, 60);
}

TEST(Optional, SwapBothEngaged) {
    std::optional<int> a(10);
    std::optional<int> b(20);

    a.swap(b);
    CHECK_EQ(*a, 20);
    CHECK_EQ(*b, 10);
}

TEST(Optional, SwapOneEngaged) {
    std::optional<int> a(10);
    std::optional<int> b;

    a.swap(b);
    CHECK_EQ(a.has_value(), false);
    CHECK_EQ(b.has_value(), true);
    CHECK_EQ(*b, 10);
}

TEST(Optional, SwapBothEmpty) {
    std::optional<int> a;
    std::optional<int> b;

    a.swap(b);
    CHECK_EQ(a.has_value(), false);
    CHECK_EQ(b.has_value(), false);
}

TEST(Optional, EqualityComparisons) {
    std::optional<int> o1(10);
    std::optional<int> o2(10);
    std::optional<int> o3(20);
    std::optional<int> empty1;
    std::optional<int> empty2;

    // Optional vs Optional
    CHECK_EQ(o1 == o2, true);
    CHECK_EQ(o1 == o3, false);
    CHECK_EQ(empty1 == empty2, true);
    CHECK_EQ(o1 == empty1, false);

    // Optional vs nullopt
    CHECK_EQ(empty1 == std::nullopt, true);
    CHECK_EQ(o1 == std::nullopt, false);
    CHECK_EQ(std::nullopt == empty1, true);

    // Optional vs Raw Value
    CHECK_EQ(o1 == 10, true);
    CHECK_EQ(o1 == 20, false);
    CHECK_EQ(empty1 == 10, false);
}

TEST(Optional, RelationalComparisons) {
    std::optional<int> empty;
    std::optional<int> low(5);
    std::optional<int> high(10);

    // In std::optional, disengaged compares less than any engaged value
    CHECK_EQ(empty < low, true);
    CHECK_EQ(low < high, true);
    CHECK_EQ(high > low, true);
    CHECK_EQ(low > empty, true);
}

TEST(Optional, NestedOptionals) {
    // optional<optional<T>> edge case: engaged outer, disengaged inner
    std::optional<std::optional<int>> nested{std::in_place, std::nullopt};

    CHECK_EQ(nested.has_value(), true);
    CHECK_EQ((*nested).has_value(), false);
    CHECK_EQ(nested == std::nullopt, false);
}

} // namespace

TEST_MAIN()