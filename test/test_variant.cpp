#include "tests.hpp"

#include <cstddef>
#include <type_traits>
#include <utility>
#include <variant>

namespace test_types {

struct TestException {};

// =============================================================================
// 1. Full Lifetime Tracker
// =============================================================================
struct Tracker {
    static inline int default_ctors    = 0;
    static inline int value_ctors      = 0;
    static inline int copy_ctors       = 0;
    static inline int move_ctors       = 0;
    static inline int copy_assigns     = 0;
    static inline int move_assigns     = 0;
    static inline int dtors            = 0;
    static inline int active_instances = 0;

    int value{0};

    static void reset_counters() noexcept {
        default_ctors = 0;
        value_ctors   = 0;
        copy_ctors    = 0;
        move_ctors    = 0;
        copy_assigns  = 0;
        move_assigns  = 0;
        dtors         = 0;
    }

    static void hard_reset() noexcept {
        reset_counters();
        active_instances = 0;
    }

    Tracker() noexcept : value(0) {
        ++default_ctors;
        ++active_instances;
    }

    explicit Tracker(int v) noexcept : value(v) {
        ++value_ctors;
        ++active_instances;
    }

    Tracker(Tracker const& other) noexcept : value(other.value) {
        ++copy_ctors;
        ++active_instances;
    }

    Tracker(Tracker&& other) noexcept : value(other.value) {
        other.value = -1;
        ++move_ctors;
        ++active_instances;
    }

    Tracker& operator=(Tracker const& other) noexcept {
        if (this != &other) {
            value = other.value;
        }
        ++copy_assigns;
        return *this;
    }

    Tracker& operator=(Tracker&& other) noexcept {
        if (this != &other) {
            value       = other.value;
            other.value = -1;
        }
        ++move_assigns;
        return *this;
    }

    ~Tracker() noexcept {
        ++dtors;
        --active_instances;
    }
};

// =============================================================================
// 2. Secondary Tracker (to test multi-type transitions)
// =============================================================================
struct OtherTracker {
    static inline int dtors            = 0;
    static inline int active_instances = 0;

    int val{0};

    static void hard_reset() noexcept {
        dtors            = 0;
        active_instances = 0;
    }

    explicit OtherTracker(int v = 0) noexcept : val(v) { ++active_instances; }
    OtherTracker(OtherTracker const& o) noexcept : val(o.val) { ++active_instances; }
    OtherTracker(OtherTracker&& o) noexcept : val(o.val) { ++active_instances; }
    OtherTracker& operator=(OtherTracker const&) = default;
    OtherTracker& operator=(OtherTracker&&)      = default;
    ~OtherTracker() noexcept {
        ++dtors;
        --active_instances;
    }
};

// =============================================================================
// 3. Move-Only Type
// =============================================================================
struct MoveOnly {
    static inline int active_instances = 0;
    int id{0};

    explicit MoveOnly(int id_val = 0) noexcept : id(id_val) { ++active_instances; }
    MoveOnly(MoveOnly const&)            = delete;
    MoveOnly& operator=(MoveOnly const&) = delete;

    MoveOnly(MoveOnly&& other) noexcept : id(other.id) {
        other.id = -1;
        ++active_instances;
    }

    MoveOnly& operator=(MoveOnly&& other) noexcept {
        if (this != &other) {
            id       = other.id;
            other.id = -1;
        }
        return *this;
    }

    ~MoveOnly() noexcept { --active_instances; }
};

// =============================================================================
// 4. Throwing-On-Copy Type (Forces valueless_by_exception on transition)
// =============================================================================
struct ThrowOnCopy {
    static inline bool should_throw = false;
    int val{0};

    explicit ThrowOnCopy(int v = 0) noexcept : val(v) {}
    ThrowOnCopy(ThrowOnCopy const& other) {
        if (should_throw) { throw TestException{}; }
        val = other.val;
    }
    ThrowOnCopy(ThrowOnCopy&&) noexcept = default;
    ThrowOnCopy& operator=(ThrowOnCopy const&) = default;
    ThrowOnCopy& operator=(ThrowOnCopy&&)      = default;
    ~ThrowOnCopy() noexcept = default;
};

// =============================================================================
// 5. Types for Triviality Tests
// =============================================================================
struct TriviallyCopyable {
    int a;
    double b;
};

struct NonTrivialDtor {
    ~NonTrivialDtor() {}
};

struct NonTrivialCopy {
    NonTrivialCopy(NonTrivialCopy const&) {}
    NonTrivialCopy(NonTrivialCopy&&) = default;
    NonTrivialCopy& operator=(NonTrivialCopy const&) = default;
    NonTrivialCopy& operator=(NonTrivialCopy&&)      = default;
};

}  // namespace test_types

using namespace test_types;

// =============================================================================
// 1. Triviality Checks (Compile-time Requirements per C++ Standard)
// =============================================================================

// A variant of purely trivial types must itself be trivially copyable, movable, and destructible
using TrivialVariant = std::variant<int, double, TriviallyCopyable>;
static_assert(std::is_trivially_destructible_v<TrivialVariant>);
static_assert(std::is_trivially_copy_constructible_v<TrivialVariant>);
static_assert(std::is_trivially_move_constructible_v<TrivialVariant>);
static_assert(std::is_trivially_copy_assignable_v<TrivialVariant>);
static_assert(std::is_trivially_move_assignable_v<TrivialVariant>);

// A variant inheriting a non-trivial destructor cannot be trivially destructible
using NonTrivialDtorVariant = std::variant<int, NonTrivialDtor>;
static_assert(!std::is_trivially_destructible_v<NonTrivialDtorVariant>);
static_assert(std::is_destructible_v<NonTrivialDtorVariant>);

// A variant with a move-only type must disable copy operations
using MoveOnlyVariant = std::variant<int, MoveOnly>;
static_assert(!std::is_copy_constructible_v<MoveOnlyVariant>);
static_assert(!std::is_copy_assignable_v<MoveOnlyVariant>);
static_assert(std::is_move_constructible_v<MoveOnlyVariant>);
static_assert(std::is_move_assignable_v<MoveOnlyVariant>);

// A variant with non-trivial copy constructor retains non-trivial copy
using NonTrivialCopyVariant = std::variant<int, NonTrivialCopy>;
static_assert(!std::is_trivially_copy_constructible_v<NonTrivialCopyVariant>);
static_assert(std::is_copy_constructible_v<NonTrivialCopyVariant>);

TEST(variant_triviality, runtime_sanity_check) {
    TrivialVariant v1{42};
    CHECK_EQ(v1.index(), 0u);
    CHECK_EQ(std::get<0>(v1), 42);

    TrivialVariant v2 = v1;  // Trivial memcpy under the hood
    CHECK_EQ(v2.index(), 0u);
    CHECK_EQ(std::get<0>(v2), 42);
}

// =============================================================================
// 2. Lifetimes: Construction, Destruction, and Emplacement
// =============================================================================

TEST(variant_lifetimes, default_ctor_constructs_first_alternative) {
    Tracker::hard_reset();
    {
        std::variant<Tracker, OtherTracker> var;
        CHECK_EQ(var.index(), 0u);
        CHECK_TRUE(std::holds_alternative<Tracker>(var));
        CHECK_EQ(Tracker::default_ctors, 1);
        CHECK_EQ(Tracker::active_instances, 1);
    }
    CHECK_EQ(Tracker::active_instances, 0);
    CHECK_EQ(Tracker::dtors, 1);
}

TEST(variant_lifetimes, value_construction_selects_correct_alternative) {
    Tracker::hard_reset();
    OtherTracker::hard_reset();
    {
        std::variant<Tracker, OtherTracker> var(std::in_place_type<OtherTracker>, 123);
        CHECK_EQ(var.index(), 1u);
        CHECK_TRUE(std::holds_alternative<OtherTracker>(var));
        CHECK_EQ(OtherTracker::active_instances, 1);
        CHECK_EQ(Tracker::active_instances, 0);
    }
    CHECK_EQ(OtherTracker::active_instances, 0);
    CHECK_EQ(OtherTracker::dtors, 1);
}

TEST(variant_lifetimes, emplace_destroys_previous_alternative) {
    Tracker::hard_reset();
    OtherTracker::hard_reset();

    std::variant<Tracker, OtherTracker> var;
    CHECK_EQ(Tracker::active_instances, 1);

    // Emplace alternative 1: must destroy alternative 0 before constructing alternative 1
    var.emplace<OtherTracker>(77);
    CHECK_EQ(var.index(), 1u);
    CHECK_EQ(Tracker::dtors, 1);
    CHECK_EQ(Tracker::active_instances, 0);
    CHECK_EQ(OtherTracker::active_instances, 1);

    // Re-emplace alternative 0: must destroy alternative 1
    var.emplace<Tracker>(42);
    CHECK_EQ(var.index(), 0u);
    CHECK_EQ(OtherTracker::dtors, 1);
    CHECK_EQ(OtherTracker::active_instances, 0);
    CHECK_EQ(Tracker::active_instances, 1);
    CHECK_EQ(std::get<Tracker>(var).value, 42);
}

// =============================================================================
// 3. Assignment Semantics: Same Alternative vs Different Alternative
// =============================================================================

TEST(variant_assignment, same_alternative_uses_assignment_operator) {
    Tracker::hard_reset();
    std::variant<Tracker, int> v1(std::in_place_type<Tracker>, 10);
    std::variant<Tracker, int> v2(std::in_place_type<Tracker>, 20);
    Tracker::reset_counters();

    // Assigning same active alternative must invoke copy assignment, NOT destruction + copy ctor
    v1 = v2;

    CHECK_EQ(v1.index(), 0u);
    CHECK_EQ(Tracker::copy_assigns, 1);
    CHECK_EQ(Tracker::copy_ctors, 0);
    CHECK_EQ(Tracker::dtors, 0);
    CHECK_EQ(std::get<Tracker>(v1).value, 20);
}

TEST(variant_assignment, different_alternative_destroys_old_and_constructs_new) {
    Tracker::hard_reset();
    OtherTracker::hard_reset();

    std::variant<Tracker, OtherTracker> v1(std::in_place_type<Tracker>, 10);
    std::variant<Tracker, OtherTracker> v2(std::in_place_type<OtherTracker>, 20);
    Tracker::reset_counters();

    // v1 transitions from Tracker -> OtherTracker: must destroy Tracker and copy-construct OtherTracker
    v1 = v2;

    CHECK_EQ(v1.index(), 1u);
    CHECK_EQ(Tracker::dtors, 1);
    CHECK_EQ(Tracker::active_instances, 0);
    CHECK_EQ(OtherTracker::active_instances, 2);  // 1 in v1, 1 in v2
}

TEST(variant_assignment, move_assignment_same_alternative_uses_move_assign) {
    Tracker::hard_reset();
    std::variant<Tracker, int> v1(std::in_place_type<Tracker>, 10);
    std::variant<Tracker, int> v2(std::in_place_type<Tracker>, 20);
    Tracker::reset_counters();

    v1 = std::move(v2);

    CHECK_EQ(v1.index(), 0u);
    CHECK_EQ(Tracker::move_assigns, 1);
    CHECK_EQ(Tracker::move_ctors, 0);
    CHECK_EQ(Tracker::dtors, 0);
    CHECK_EQ(std::get<Tracker>(v1).value, 20);
    CHECK_EQ(std::get<Tracker>(v2).value, -1);  // Poisoned by move
}

// =============================================================================
// 4. Exception Safety: valueless_by_exception
// =============================================================================

TEST(variant_exceptions, transition_throw_leaves_variant_valueless) {
    ThrowOnCopy::should_throw = false;
    std::variant<int, ThrowOnCopy> var(42);
    CHECK_FALSE(var.valueless_by_exception());
    CHECK_EQ(var.index(), 0u);

    ThrowOnCopy val(99);
    ThrowOnCopy::should_throw = true;

    bool caught = false;
    try {
        // Assigning to a different alternative requires constructing ThrowOnCopy.
        // If copy construction throws, the variant is left without a valid value.
        var.emplace<ThrowOnCopy>(val);
    } catch (TestException const&) {
        caught = true;
    }

    CHECK_TRUE(caught);
    CHECK_TRUE(var.valueless_by_exception());
    CHECK_EQ(var.index(), std::variant_npos);

    // Attempting std::get on a valueless variant must throw std::bad_variant_access
    bool bad_access = false;
    try {
        (void)std::get<0>(var);
    } catch (std::bad_variant_access const&) {
        bad_access = true;
    }
    CHECK_TRUE(bad_access);

    // Recovery from valueless state: emplace or move assign an exception-safe type
    var.emplace<int>(100);
    CHECK_FALSE(var.valueless_by_exception());
    CHECK_EQ(var.index(), 0u);
    CHECK_EQ(std::get<int>(var), 100);
}

// =============================================================================
// 5. Visitation and std::get_if
// =============================================================================

TEST(variant_visitation, visit_returns_active_value) {
    std::variant<int, double, char const*> v = "freestanding";

    int branch = 0;
    std::visit(
        [&](auto const& val) {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, int>) {
                branch = 1;
            } else if constexpr (std::is_same_v<T, double>) {
                branch = 2;
            } else if constexpr (std::is_same_v<T, char const*>) {
                branch = 3;
            }
        },
        v);

    CHECK_EQ(branch, 3);
    CHECK_NE(std::get_if<char const*>(&v), nullptr);
    CHECK_EQ(std::get_if<int>(&v), nullptr);
}

// =============================================================================
// 6. Large Variant (> 256 alternatives)
// =============================================================================
// Many std::variant implementations switch their internal index discriminator
// from uint8_t (max 255/256) to uint16_t when sizeof...(Types) exceeds 255/256.
// We generate a 300-type variant to verify index sizing, lookup, and visitation.

template <size_t N>
struct Tag {
    static constexpr size_t id = N;
};

template <typename IndexSequence>
struct VariantGenerator;

template <size_t... Is>
struct VariantGenerator<std::index_sequence<Is...>> {
    using type = std::variant<Tag<Is>...>;
};

using BigVariant = typename VariantGenerator<std::make_index_sequence<300>>::type;

// Verify discriminator growth: 300 alternatives cannot fit in an 8-bit index
static_assert(std::variant_size_v<BigVariant> == 300);

TEST(variant_large, index_exceeding_255_preserves_correct_alternative) {
    // 1. Boundary: index 0
    BigVariant v0{std::in_place_index<0>};
    CHECK_EQ(v0.index(), 0u);

    // 2. Boundary: index 255 (highest 8-bit value)
    BigVariant v255{std::in_place_index<255>};
    CHECK_EQ(v255.index(), 255u);

    // 3. Overflow Boundary: index 256 (wraps to 0 if discriminator is improperly truncated to uint8_t)
    BigVariant v256{std::in_place_index<256>};
    CHECK_EQ(v256.index(), 256u);
    CHECK_TRUE(std::holds_alternative<Tag<256>>(v256));

    // 4. End element: index 299
    BigVariant v299{std::in_place_index<299>};
    CHECK_EQ(v299.index(), 299u);
    CHECK_TRUE(std::holds_alternative<Tag<299>>(v299));
}

TEST(variant_large, visitation_on_high_index) {
    BigVariant v{std::in_place_index<275>};

    size_t visited_id = 0;
    std::visit([&](auto const& val) { visited_id = val.id; }, v);

    CHECK_EQ(visited_id, 275u);

    // Emplace across the 256 boundary and re-visit
    v.emplace<Tag<42>>();
    CHECK_EQ(v.index(), 42u);

    std::visit([&](auto const& val) { visited_id = val.id; }, v);
    CHECK_EQ(visited_id, 42u);
}

TEST_MAIN()