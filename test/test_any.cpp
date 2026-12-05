#include <array>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <any>
#include <vector>

#include "tests.hpp"

// namespace ns = your_namespace;
namespace ns = std;

namespace any_test_helpers {

struct LifetimeTracker {
    inline static int alive = 0;
    inline static int copies = 0;
    inline static int moves = 0;
    inline static int destroyed = 0;

    static void reset_counts() noexcept {
        alive = 0;
        copies = 0;
        moves = 0;
        destroyed = 0;
    }

    int value = 0;
    const LifetimeTracker* self_ptr = nullptr; // Detects broken memcpy of non-trivially relocatable SBO types!

    explicit LifetimeTracker(int v = 0) noexcept : value(v), self_ptr(this) { ++alive; }
    LifetimeTracker(const LifetimeTracker& o) : value(o.value), self_ptr(this) {
        ++alive;
        ++copies;
    }
    LifetimeTracker(LifetimeTracker&& o) noexcept : value(o.value), self_ptr(this) {
        o.value = -1;
        ++alive;
        ++moves;
    }
    LifetimeTracker& operator=(const LifetimeTracker& o) {
        value = o.value;
        ++copies;
        return *this;
    }
    LifetimeTracker& operator=(LifetimeTracker&& o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }
    ~LifetimeTracker() {
        --alive;
        ++destroyed;
    }

    bool valid_self() const noexcept { return self_ptr == this; }
};

// Large type: guaranteed to exceed SBO buffer -> heap allocated
struct LargeObject {
    std::array<int, 32> data{};
    const LargeObject* self_ptr = nullptr;

    explicit LargeObject(int seed = 42) noexcept : self_ptr(this) {
        for (size_t i = 0; i < data.size(); ++i) data[i] = seed + static_cast<int>(i);
    }
    LargeObject(const LargeObject& o) : data(o.data), self_ptr(this) {}
    LargeObject(LargeObject&& o) noexcept : data(o.data), self_ptr(this) {
        o.data.fill(-999);
    }
    bool valid_self() const noexcept { return self_ptr == this; }
};

// Small type with POTENTIALLY-THROWING move constructor:
// Standard mandates this MUST NOT use SBO (must heap-allocate so swap stays noexcept)
struct ThrowingMoveSmall {
    int x = 0;
    inline static bool throw_on_copy = false;

    explicit ThrowingMoveSmall(int v) noexcept : x(v) {}
    ThrowingMoveSmall(const ThrowingMoveSmall& o) : x(o.x) {
        if (throw_on_copy) throw std::runtime_error("copy failed");
    }
    ThrowingMoveSmall(ThrowingMoveSmall&& o) noexcept(false) : x(o.x) {
        o.x = -1;
    }
};

// Over-aligned small type: tests alignment fallback to heap if alignof(T) > alignof(Storage)
struct alignas(64) OverAlignedSmall {
    int x = 7;
};

// Multi-argument & initializer_list construction helper
struct InitListType {
    std::vector<int> vec;
    int tag = 0;

    InitListType(std::initializer_list<int> il, int t) : vec(il), tag(t) {}
};

// Move-only type: must be rejected by std::any constraints
struct MoveOnly {
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
    MoveOnly(const MoveOnly&) = delete;
};

} // namespace any_test_helpers

using namespace any_test_helpers;

// ============================================================================
// 1. Static Type Traits & SFINAE Constraints
// ============================================================================

TEST(any, type_traits_and_constraints) {
    static_assert(std::is_default_constructible_v<ns::any>);
    static_assert(std::is_nothrow_default_constructible_v<ns::any>);
    static_assert(std::is_copy_constructible_v<ns::any>);
    static_assert(std::is_nothrow_move_constructible_v<ns::any>);
    static_assert(std::is_copy_assignable_v<ns::any>);
    static_assert(std::is_nothrow_move_assignable_v<ns::any>);
    static_assert(std::is_nothrow_swappable_v<ns::any>);
    static_assert(std::is_nothrow_destructible_v<ns::any>);

    // Move-only types must NOT satisfy constructible/assignable constraints
    static_assert(!std::is_constructible_v<ns::any, MoveOnly>);
    static_assert(!std::is_constructible_v<ns::any, MoveOnly&&>);
    static_assert(!std::is_assignable_v<ns::any&, MoveOnly>);
    static_assert(!std::is_assignable_v<ns::any&, MoveOnly&&>);

    // in_place_type with non-copyable type must be constrained out
    static_assert(!std::is_constructible_v<ns::any, std::in_place_type_t<MoveOnly>>);

    CHECK_TRUE(true);
}

// ============================================================================
// 2. Default Construction, Empty State & Reset
// ============================================================================

TEST(any, empty_and_reset) {
    ns::any a;
    CHECK_FALSE(a.has_value());
    CHECK_TRUE(a.type() == typeid(void));
    CHECK_EQ(ns::any_cast<int>(&a), nullptr);

    const ns::any& ca = a;
    CHECK_EQ(ns::any_cast<int>(&ca), nullptr);

    // Resetting an already empty any is a no-op
    a.reset();
    CHECK_FALSE(a.has_value());
    CHECK_TRUE(a.type() == typeid(void));

    // Populate and reset
    a = 123;
    CHECK_TRUE(a.has_value());
    CHECK_TRUE(a.type() == typeid(int));
    a.reset();
    CHECK_FALSE(a.has_value());
    CHECK_TRUE(a.type() == typeid(void));
    CHECK_EQ(ns::any_cast<int>(&a), nullptr);
}

// ============================================================================
// 3. Value Construction, Decay Semantics & In-Place / make_any
// ============================================================================

TEST(any, value_and_decay_construction) {
    // Basic SBO value
    ns::any a = 42;
    CHECK_TRUE(a.has_value());
    CHECK_TRUE(a.type() == typeid(int));
    CHECK_EQ(ns::any_cast<int>(a), 42);

    // Const & reference decay
    const int cx = 99;
    const int& crx = cx;
    ns::any b(crx);
    CHECK_TRUE(b.type() == typeid(int));
    CHECK_EQ(ns::any_cast<int>(b), 99);

    // Array-to-pointer decay
    int arr[4] = {1, 2, 3, 4};
    ns::any c(arr);
    CHECK_TRUE(c.type() == typeid(int*));
    CHECK_EQ(ns::any_cast<int*>(c), &arr[0]);
    CHECK_EQ(ns::any_cast<int[4]>(&c), nullptr);

    // String literal decays to const char*
    ns::any d("hello");
    CHECK_TRUE(d.type() == typeid(const char*));
    CHECK_EQ(std::strcmp(ns::any_cast<const char*>(d), "hello"), 0);
}

TEST(any, in_place_and_make_any) {
    // in_place_type with multiple args
    ns::any a(std::in_place_type<std::string>, 5, 'x');
    CHECK_TRUE(a.has_value());
    CHECK_TRUE(a.type() == typeid(std::string));
    CHECK_EQ(ns::any_cast<std::string&>(a), std::string("xxxxx"));

    // in_place_type with initializer_list
    ns::any b(std::in_place_type<InitListType>, {10, 20, 30}, 7);
    CHECK_EQ(ns::any_cast<InitListType&>(b).vec.size(), 3u);
    CHECK_EQ(ns::any_cast<InitListType&>(b).vec[1], 20);
    CHECK_EQ(ns::any_cast<InitListType&>(b).tag, 7);

    // in_place_type decays cv-qualifiers
    ns::any c(std::in_place_type<const int>, 55);
    CHECK_TRUE(c.type() == typeid(int));
    CHECK_EQ(ns::any_cast<int>(c), 55);

    // make_any
    auto d = ns::make_any<std::string>("made");
    CHECK_EQ(ns::any_cast<std::string>(d), std::string("made"));

    auto e = ns::make_any<InitListType>({1, 2}, 9);
    CHECK_EQ(ns::any_cast<InitListType>(e).tag, 9);
}

// ============================================================================
// 4. Emplace (Replacing Empty, SBO, and Heap Objects)
// ============================================================================

TEST(any, emplace) {
    LifetimeTracker::reset_counts();
    {
        ns::any a;
        auto& ref1 = a.emplace<LifetimeTracker>(10);
        CHECK_EQ(ref1.value, 10);
        CHECK_TRUE(ref1.valid_self());
        CHECK_EQ(LifetimeTracker::alive, 1);

        // Emplace over existing SBO object must destroy old object first
        auto& ref2 = a.emplace<LifetimeTracker>(20);
        CHECK_EQ(ref2.value, 20);
        CHECK_TRUE(ref2.valid_self());
        CHECK_EQ(LifetimeTracker::alive, 1);
        CHECK_EQ(LifetimeTracker::destroyed, 1);

        // Emplace large heap object over SBO object
        auto& large = a.emplace<LargeObject>(100);
        CHECK_EQ(LifetimeTracker::alive, 0);
        CHECK_EQ(large.data[0], 100);
        CHECK_TRUE(large.valid_self());

        // Emplace initializer_list overload
        auto& il = a.emplace<InitListType>({4, 5, 6}, 3);
        CHECK_EQ(il.vec.size(), 3u);
        CHECK_EQ(il.tag, 3);
    }
    CHECK_EQ(LifetimeTracker::alive, 0);
}

// ============================================================================
// 5. Lifetime Tracking, Self-Pointer Relocation & Heap vs. SBO
// ============================================================================

TEST(any, lifetime_and_self_pointer_sbo) {
    LifetimeTracker::reset_counts();
    {
        ns::any a(std::in_place_type<LifetimeTracker>, 77);
        CHECK_EQ(LifetimeTracker::alive, 1);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(a).valid_self());

        // Copy construct
        ns::any b = a;
        CHECK_EQ(LifetimeTracker::alive, 2);
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(b).value, 77);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(b).valid_self());

        // Move construct: source MUST become empty per [any.cons]
        ns::any c = std::move(b);
        CHECK_FALSE(b.has_value());
        CHECK_TRUE(b.type() == typeid(void));
        CHECK_TRUE(c.has_value());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(c).value, 77);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(c).valid_self());
    }
    CHECK_EQ(LifetimeTracker::alive, 0);
}

TEST(any, large_heap_and_overaligned_types) {
    // Large object (heap path)
    ns::any a(std::in_place_type<LargeObject>, 5);
    CHECK_TRUE(ns::any_cast<LargeObject&>(a).valid_self());
    CHECK_EQ(ns::any_cast<LargeObject&>(a).data[31], 36);

    ns::any b = a;
    CHECK_TRUE(ns::any_cast<LargeObject&>(b).valid_self());
    CHECK_EQ(ns::any_cast<LargeObject&>(b).data[31], 36);

    ns::any c = std::move(a);
    CHECK_FALSE(a.has_value());
    CHECK_TRUE(ns::any_cast<LargeObject&>(c).valid_self());
    CHECK_EQ(ns::any_cast<LargeObject&>(c).data[31], 36);

    // Over-aligned object
    ns::any aligned(std::in_place_type<OverAlignedSmall>);
    auto* ptr = ns::any_cast<OverAlignedSmall>(&aligned);
    CHECK_NE(ptr, nullptr);
    CHECK_EQ(reinterpret_cast<uintptr_t>(ptr) % 64, 0u);
    CHECK_EQ(ptr->x, 7);
}

// ============================================================================
// 6. Copy Assignment, Move Assignment, Self-Assignment & Strong Exception Safety
// ============================================================================

TEST(any, assignments_and_self_assignment) {
    LifetimeTracker::reset_counts();
    {
        ns::any a(std::in_place_type<LifetimeTracker>, 11);
        ns::any b(std::in_place_type<LifetimeTracker>, 22);

        // Copy assign SBO -> SBO
        b = a;
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(b).value, 11);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(b).valid_self());
        CHECK_EQ(LifetimeTracker::alive, 2);

        // Self copy-assignment
        auto& b_ref = b;
        b = b_ref;
        CHECK_TRUE(b.has_value());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(b).value, 11);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(b).valid_self());

        // Move assign SBO -> SBO (rhs must become empty!)
        ns::any c(std::in_place_type<LifetimeTracker>, 33);
        b = std::move(c);
        CHECK_FALSE(c.has_value());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(b).value, 33);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(b).valid_self());
        CHECK_EQ(LifetimeTracker::alive, 2);

        // Self move-assignment
        b = std::move(b_ref);
        CHECK_TRUE(b.has_value());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(b).value, 33);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(b).valid_self());

        // Converting value assignment
        b = std::string("replaced");
        CHECK_EQ(LifetimeTracker::alive, 1);
        CHECK_EQ(ns::any_cast<std::string&>(b), std::string("replaced"));

        // Assign from empty any
        ns::any empty;
        a = empty;
        CHECK_FALSE(a.has_value());
        CHECK_EQ(LifetimeTracker::alive, 0);
    }
    CHECK_EQ(LifetimeTracker::alive, 0);
}

TEST(any, strong_exception_safety_on_copy_assign) {
    ThrowingMoveSmall::throw_on_copy = false;
    ns::any target = 999;
    ns::any source(std::in_place_type<ThrowingMoveSmall>, 42);

    ThrowingMoveSmall::throw_on_copy = true;
    bool caught = false;
    try {
        target = source;
    } catch (const std::runtime_error&) {
        caught = true;
    }
    ThrowingMoveSmall::throw_on_copy = false;

    CHECK_TRUE(caught);
    // Strong guarantee: target MUST still hold 999!
    CHECK_TRUE(target.has_value());
    CHECK_TRUE(target.type() == typeid(int));
    CHECK_EQ(ns::any_cast<int>(target), 999);
}

// ============================================================================
// 7. Swap Matrix (Empty, SBO, Heap, Throwing-Move Small, Self-Swap)
// ============================================================================

TEST(any, swap_all_combinations) {
    LifetimeTracker::reset_counts();
    {
        ns::any empty1, empty2;
        ns::any sbo1(std::in_place_type<LifetimeTracker>, 1);
        ns::any sbo2(std::in_place_type<LifetimeTracker>, 2);
        ns::any heap1(std::in_place_type<LargeObject>, 10);
        ns::any heap2(std::in_place_type<LargeObject>, 20);
        ns::any throw_move(std::in_place_type<ThrowingMoveSmall>, 88);

        // 1. Empty <-> Empty
        empty1.swap(empty2);
        CHECK_FALSE(empty1.has_value());
        CHECK_FALSE(empty2.has_value());

        // 2. SBO <-> Empty
        sbo1.swap(empty1);
        CHECK_FALSE(sbo1.has_value());
        CHECK_TRUE(empty1.has_value());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(empty1).value, 1);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(empty1).valid_self());
        empty1.swap(sbo1); // swap back

        // 3. SBO <-> SBO
        sbo1.swap(sbo2);
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(sbo1).value, 2);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(sbo1).valid_self());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(sbo2).value, 1);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(sbo2).valid_self());

        // 4. Heap <-> Heap
        heap1.swap(heap2);
        CHECK_EQ(ns::any_cast<LargeObject&>(heap1).data[0], 20);
        CHECK_TRUE(ns::any_cast<LargeObject&>(heap1).valid_self());
        CHECK_EQ(ns::any_cast<LargeObject&>(heap2).data[0], 10);
        CHECK_TRUE(ns::any_cast<LargeObject&>(heap2).valid_self());

        // 5. SBO <-> Heap
        sbo1.swap(heap1);
        CHECK_EQ(ns::any_cast<LargeObject&>(sbo1).data[0], 20);
        CHECK_TRUE(ns::any_cast<LargeObject&>(sbo1).valid_self());
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(heap1).value, 2);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(heap1).valid_self());

        // 6. Throwing-move small <-> SBO (must stay noexcept!)
        static_assert(noexcept(sbo2.swap(throw_move)));
        sbo2.swap(throw_move);
        CHECK_EQ(ns::any_cast<ThrowingMoveSmall&>(sbo2).x, 88);
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(throw_move).value, 1);
        CHECK_TRUE(ns::any_cast<LifetimeTracker&>(throw_move).valid_self());

        // 7. Self-swap & ADL swap
        sbo2.swap(sbo2);
        CHECK_EQ(ns::any_cast<ThrowingMoveSmall&>(sbo2).x, 88);

        using std::swap;
        swap(sbo2, throw_move);
        CHECK_EQ(ns::any_cast<LifetimeTracker&>(sbo2).value, 1);
        CHECK_EQ(ns::any_cast<ThrowingMoveSmall&>(throw_move).x, 88);
    }
    CHECK_EQ(LifetimeTracker::alive, 0);
}

// ============================================================================
// 8. any_cast Overloads (Pointer, Const Pointer, Lvalue, Rvalue, bad_any_cast)
// ============================================================================

TEST(any, any_cast_overloads_and_exceptions) {
    ns::any a = std::string("hello world");
    const ns::any& ca = a;

    // Pointer casts (valid & cv-qualified)
    auto* p = ns::any_cast<std::string>(&a);
    CHECK_NE(p, nullptr);
    CHECK_EQ(*p, std::string("hello world"));

    auto* cp = ns::any_cast<const std::string>(&a);
    CHECK_NE(cp, nullptr);
    CHECK_EQ(*cp, std::string("hello world"));

    auto* cpa = ns::any_cast<std::string>(&ca);
    CHECK_NE(cpa, nullptr);
    CHECK_EQ(*cpa, std::string("hello world"));

    // Pointer casts (wrong type & nullptr operand)
    CHECK_EQ(ns::any_cast<int>(&a), nullptr);
    CHECK_EQ(ns::any_cast<int>(&ca), nullptr);
    ns::any* null_any = nullptr;
    const ns::any* null_cany = nullptr;
    CHECK_EQ(ns::any_cast<std::string>(null_any), nullptr);
    CHECK_EQ(ns::any_cast<std::string>(null_cany), nullptr);

    // Reference casts & mutation
    ns::any_cast<std::string&>(a) += "!";
    CHECK_EQ(ns::any_cast<const std::string&>(ca), std::string("hello world!"));
    CHECK_EQ(ns::any_cast<std::string>(ca), std::string("hello world!"));

    // Rvalue any_cast moves out of the contained object (any remains has_value() == true!)
    std::string moved_out = ns::any_cast<std::string>(std::move(a));
    CHECK_EQ(moved_out, std::string("hello world!"));
    CHECK_TRUE(a.has_value()); // Standard: any_cast<T>(any&&) moves the contained value, does NOT reset the any!

    // bad_any_cast on wrong type
    bool threw_wrong_type = false;
    try {
        (void)ns::any_cast<int>(a);
    } catch (const ns::bad_any_cast& e) {
        threw_wrong_type = true;
        CHECK_NE(e.what(), nullptr);
    }
    CHECK_TRUE(threw_wrong_type);

    // bad_any_cast on empty any
    ns::any empty;
    bool threw_empty = false;
    try {
        (void)ns::any_cast<int>(empty);
    } catch (const ns::bad_any_cast&) {
        threw_empty = true;
    }
    CHECK_TRUE(threw_empty);
}

TEST_MAIN();