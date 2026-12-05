#include "gtest.hpp"
#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace {

// --- Test Helpers & Fixtures ---

struct Incomplete;  // Forward declaration for incomplete type checks

struct Base {
    int val          = 10;
    bool* destroyed  = nullptr;
    constexpr Base() = default;
    constexpr explicit Base(int v, bool* d = nullptr): val(v), destroyed(d) {}
    constexpr virtual ~Base() {
        if (destroyed) *destroyed = true;
    }
};

struct Derived: Base {
    int extra           = 20;
    constexpr Derived() = default;
    constexpr explicit Derived(int v, int e = 20, bool* d = nullptr): Base(v, d), extra(e) {}
};

// Stateful custom deleter
struct TrackingDeleter {
    int id            = 0;
    int* delete_count = nullptr;

    constexpr TrackingDeleter() = default;
    constexpr explicit TrackingDeleter(int i, int* count = nullptr): id(i), delete_count(count) {}

    template<class T> constexpr void operator()(T* ptr) const noexcept {
        if (delete_count) ++(*delete_count);
        delete ptr;
    }
};

// Convertible deleter (DerivedDeleter -> BaseDeleter)
struct BaseDeleter {
    int tag = 0;
    template<class T> constexpr void operator()(T* ptr) const noexcept { delete ptr; }
};

struct DerivedDeleter: BaseDeleter {
    constexpr DerivedDeleter() = default;
    constexpr explicit DerivedDeleter(int t): BaseDeleter{t} {}
};

// Move-only deleter
struct MoveOnlyDeleter {
    int state                   = 0;
    constexpr MoveOnlyDeleter() = default;
    constexpr explicit MoveOnlyDeleter(int s): state(s) {}
    MoveOnlyDeleter(MoveOnlyDeleter const&)            = delete;
    MoveOnlyDeleter& operator=(MoveOnlyDeleter const&) = delete;
    constexpr MoveOnlyDeleter(MoveOnlyDeleter&& other) noexcept: state(other.state) {
        other.state = -1;
    }
    constexpr MoveOnlyDeleter& operator=(MoveOnlyDeleter&& other) noexcept {
        state       = other.state;
        other.state = -1;
        return *this;
    }

    template<class T> constexpr void operator()(T* ptr) const noexcept { delete ptr; }
};

// Fancy pointer support ([unique.ptr.single.general]/4-5)
template<class T> struct FancyPtr {
    T* raw = nullptr;

    constexpr FancyPtr() noexcept = default;
    constexpr FancyPtr(std::nullptr_t) noexcept: raw(nullptr) {}
    constexpr explicit FancyPtr(T* p) noexcept: raw(p) {}

    constexpr T& operator*() const noexcept { return *raw; }
    constexpr T* operator->() const noexcept { return raw; }
    constexpr explicit operator bool() const noexcept { return raw != nullptr; }

    friend constexpr bool operator==(FancyPtr a, FancyPtr b) noexcept { return a.raw == b.raw; }
    friend constexpr auto operator<=>(FancyPtr a, FancyPtr b) noexcept { return a.raw <=> b.raw; }
};

struct FancyDeleter {
    using pointer = FancyPtr<int>;
    int* count    = nullptr;
    constexpr void operator()(pointer p) const noexcept {
        if (count) ++(*count);
        delete p.raw;
    }
};

// Helper to verify [unique.ptr.single.modifiers]/3 (reset destroys old_p AFTER updating stored ptr)
struct SelfDestructingNode {
    std::unique_ptr<SelfDestructingNode>* owner_slot = nullptr;
    bool* observed_null_during_dtor                  = nullptr;

    ~SelfDestructingNode() {
        if (owner_slot && observed_null_during_dtor) {
            *observed_null_during_dtor = (owner_slot->get() == nullptr);
        }
    }
};

// Constexpr test runner
constexpr bool test_constexpr_unique_ptr() {
    auto p1 = std::make_unique<int>(42);
    if (!p1 || *p1 != 42) return false;

    auto p2 = std::move(p1);
    if (p1 != nullptr || *p2 != 42) return false;

    p2.reset(new int(99));
    if (*p2 != 99) return false;

    auto arr = std::make_unique<int[]>(3);
    arr[0]   = 1;
    arr[1]   = 2;
    arr[2]   = 3;
    if (arr[0] + arr[1] + arr[2] != 6) return false;

    auto arr_ow = std::make_unique_for_overwrite<int[]>(2);
    arr_ow[0]   = 10;
    arr_ow[1]   = 20;
    if (arr_ow[0] + arr_ow[1] != 30) return false;

    return true;
}

}  // namespace

// ============================================================================
// 20.4.1.1 General & 20.4.1.2 Default deleters
// ============================================================================

TEST(unique_ptr_general, traits_and_incomplete_types) {
    // Non-copyable, movable
    static_assert(!std::is_copy_constructible_v<std::unique_ptr<int>>);
    static_assert(!std::is_copy_assignable_v<std::unique_ptr<int>>);
    static_assert(std::is_move_constructible_v<std::unique_ptr<int>>);
    static_assert(std::is_move_assignable_v<std::unique_ptr<int>>);

    // Incomplete type support in declarations
    static_assert(sizeof(std::unique_ptr<Incomplete>) == sizeof(void*));
    static_assert(std::is_default_constructible_v<std::default_delete<Incomplete>>);

    // Default deleter converting constructors
    static_assert(std::is_constructible_v<std::default_delete<Base>, std::default_delete<Derived>>);
    static_assert(
        !std::is_constructible_v<std::default_delete<Derived>, std::default_delete<Base>>
    );

    // Array default deleter constraints: U(*)[] convertible to T(*)[]
    static_assert(
        std::is_constructible_v<std::default_delete<int const[]>, std::default_delete<int[]>>
    );
    static_assert(
        !std::is_constructible_v<std::default_delete<Base[]>, std::default_delete<Derived[]>>
    );

    int deletes = 0;
    {
        std::unique_ptr<int, TrackingDeleter> ptr(new int(7), TrackingDeleter{1, &deletes});
        CHECK_EQ(*ptr, 7);
    }
    CHECK_EQ(deletes, 1);
}

TEST(unique_ptr_general, fancy_pointer_typedef) {
    using UP = std::unique_ptr<int, FancyDeleter>;
    static_assert(std::same_as<UP::pointer, FancyPtr<int>>);
    static_assert(std::same_as<UP::element_type, int>);
    static_assert(std::same_as<UP::deleter_type, FancyDeleter>);

    int count = 0;
    {
        UP p(FancyPtr<int>(new int(123)), FancyDeleter{&count});
        CHECK_TRUE(static_cast<bool>(p));
        CHECK_EQ(*p, 123);
    }
    CHECK_EQ(count, 1);
}

// ============================================================================
// 20.4.1.3 unique_ptr for single objects
// ============================================================================

TEST(unique_ptr_single, constructors) {
    // Default and nullptr constructors
    std::unique_ptr<int> p_def;
    std::unique_ptr<int> p_null(nullptr);
    CHECK_EQ(p_def.get(), nullptr);
    CHECK_EQ(p_null.get(), nullptr);
    CHECK_FALSE(static_cast<bool>(p_def));

    // Pointer constructor
    std::unique_ptr<int> p_raw(new int(10));
    CHECK_NE(p_raw.get(), nullptr);
    CHECK_EQ(*p_raw, 10);

    // Pointer + lvalue deleter (copies deleter)
    int count = 0;
    TrackingDeleter del{42, &count};
    {
        std::unique_ptr<int, TrackingDeleter> p_copy_del(new int(20), del);
        CHECK_EQ(p_copy_del.get_deleter().id, 42);
    }
    CHECK_EQ(count, 1);

    // Pointer + rvalue move-only deleter
    {
        std::unique_ptr<int, MoveOnlyDeleter> p_move_del(new int(30), MoveOnlyDeleter{99});
        CHECK_EQ(p_move_del.get_deleter().state, 99);
    }

    // Reference deleter type D& (binds to lvalue, rvalue ctor deleted)
    static_assert(!std::is_constructible_v<
                  std::unique_ptr<int, TrackingDeleter const&>, int*, TrackingDeleter>);
    {
        std::unique_ptr<int, TrackingDeleter&> p_ref_del(new int(40), del);
        CHECK_EQ(&p_ref_del.get_deleter(), &del);
    }
    CHECK_EQ(count, 2);

    // Function pointer deleter constraints ([unique.ptr.single.ctor]/1, 5)
    using FnDel = void (*)(int*);
    static_assert(!std::is_default_constructible_v<std::unique_ptr<int, FnDel>>);
    static_assert(!std::is_constructible_v<std::unique_ptr<int, FnDel>, int*>);
    static_assert(std::is_constructible_v<std::unique_ptr<int, FnDel>, int*, FnDel>);
}

TEST(unique_ptr_single, move_and_converting_constructors) {
    bool destroyed = false;
    std::unique_ptr<Derived, DerivedDeleter> d_ptr(
        new Derived(5, 15, &destroyed), DerivedDeleter{77}
    );

    // Converting move constructor: Derived -> Base, DerivedDeleter -> BaseDeleter
    std::unique_ptr<Base, BaseDeleter> b_ptr(std::move(d_ptr));
    CHECK_EQ(d_ptr.get(), nullptr);
    CHECK_NE(b_ptr.get(), nullptr);
    CHECK_EQ(b_ptr->val, 5);
    CHECK_EQ(b_ptr.get_deleter().tag, 77);
    CHECK_FALSE(destroyed);

    // Reference deleter move construction shares reference
    int count = 0;
    TrackingDeleter del{11, &count};
    std::unique_ptr<int, TrackingDeleter&> r1(new int(1), del);
    std::unique_ptr<int, TrackingDeleter&> r2(std::move(r1));
    CHECK_EQ(r1.get(), nullptr);
    CHECK_EQ(&r2.get_deleter(), &del);
    r2.reset();
    CHECK_EQ(count, 1);
}

TEST(unique_ptr_single, assignment) {
    int count1 = 0, count2 = 0;
    std::unique_ptr<int, TrackingDeleter> p1(new int(1), TrackingDeleter{1, &count1});
    std::unique_ptr<int, TrackingDeleter> p2(new int(2), TrackingDeleter{2, &count2});

    // Move assignment disposes old resource and transfers deleter
    p1 = std::move(p2);
    CHECK_EQ(count1, 1);
    CHECK_EQ(p2.get(), nullptr);
    CHECK_EQ(*p1, 2);
    CHECK_EQ(p1.get_deleter().id, 2);

    // Self move-assignment leaves state unchanged ([unique.ptr.single.asgn]/4)
    auto* raw_before = p1.get();
    p1               = std::move(p1);
    CHECK_EQ(p1.get(), raw_before);
    CHECK_EQ(count2, 0);

    // Converting move assignment
    std::unique_ptr<Derived, DerivedDeleter> d(new Derived(9), DerivedDeleter{55});
    std::unique_ptr<Base, BaseDeleter> b;
    b = std::move(d);
    CHECK_EQ(d.get(), nullptr);
    CHECK_EQ(b->val, 9);
    CHECK_EQ(b.get_deleter().tag, 55);

    // nullptr assignment
    p1 = nullptr;
    CHECK_EQ(p1.get(), nullptr);
    CHECK_EQ(count2, 1);
}

TEST(unique_ptr_single, observers_and_modifiers) {
    auto p = std::make_unique<Derived>(100, 200);
    CHECK_TRUE(static_cast<bool>(p));
    CHECK_EQ((*p).val, 100);
    CHECK_EQ(p->extra, 200);

    auto const& cp = p;
    CHECK_EQ(cp.get(), p.get());
    (void)cp.get_deleter();

    // release() relinquishes ownership without deleting
    Derived* raw = p.release();
    CHECK_EQ(p.get(), nullptr);
    CHECK_FALSE(static_cast<bool>(p));
    delete raw;

    // swap()
    auto a = std::make_unique<int>(1);
    auto b = std::make_unique<int>(2);
    a.swap(b);
    CHECK_EQ(*a, 2);
    CHECK_EQ(*b, 1);

    // reset() updates stored pointer BEFORE invoking deleter ([unique.ptr.single.modifiers]/3)
    bool observed_null = false;
    std::unique_ptr<SelfDestructingNode> self_ptr(new SelfDestructingNode{});
    self_ptr->owner_slot                = &self_ptr;
    self_ptr->observed_null_during_dtor = &observed_null;

    self_ptr.reset();
    CHECK_TRUE(observed_null);
    CHECK_EQ(self_ptr.get(), nullptr);
}

// ============================================================================
// 20.4.1.4 unique_ptr for array objects with a runtime length
// ============================================================================

TEST(unique_ptr_runtime_array, array_specialization) {
    // Array specialization constraints ([unique.ptr.runtime.general]/1)
    static_assert(!std::is_constructible_v<std::unique_ptr<Base[]>, Derived*>);
    static_assert(!std::is_constructible_v<std::unique_ptr<Base[]>, std::unique_ptr<Derived[]>>);
    static_assert(!std::is_constructible_v<std::unique_ptr<int[]>, std::unique_ptr<int>>);
    static_assert(!std::is_constructible_v<std::unique_ptr<int>, std::unique_ptr<int[]>>);

    // Qualification conversion T(*)[] -> const T(*)[] is permitted
    static_assert(std::is_constructible_v<std::unique_ptr<int const[]>, int*>);
    static_assert(std::is_constructible_v<std::unique_ptr<int const[]>, std::unique_ptr<int[]>>);

    // No operator* or operator->
    []<class T = int> {
        static_assert(!requires(std::unique_ptr<T[]> p) { *p; });
        static_assert(!requires(std::unique_ptr<T[]> p) { p.operator->(); });
    }();

    int dtor_count = 0;
    {
        auto arr = std::make_unique<Base[]>(3);
        for (int i = 0; i < 3; ++i) {
            arr[i].val       = i * 10;
            arr[i].destroyed = nullptr;
        }
        CHECK_EQ(arr[0].val, 0);
        CHECK_EQ(arr[1].val, 10);
        CHECK_EQ(arr[2].val, 20);

        // Converting move to const Base[]
        std::unique_ptr<Base const[]> carr = std::move(arr);
        CHECK_EQ(arr.get(), nullptr);
        CHECK_EQ(carr[2].val, 20);
    }

    // Custom deleter with array
    std::unique_ptr<int[], TrackingDeleter> custom_arr(
        new int[2]{5, 6}, TrackingDeleter{3, &dtor_count}
    );
    CHECK_EQ(custom_arr[0], 5);
    CHECK_EQ(custom_arr[1], 6);
    custom_arr.reset();
    CHECK_EQ(dtor_count, 1);
    CHECK_EQ(custom_arr.get(), nullptr);
}

// ============================================================================
// 20.4.1.5 Creation
// ============================================================================

TEST(unique_ptr_creation, make_unique_variants) {
    // Single object value-initialization & arguments
    auto p_val = std::make_unique<int>();
    CHECK_EQ(*p_val, 0);

    auto p_args = std::make_unique<Derived>(11, 22);
    CHECK_EQ(p_args->val, 11);
    CHECK_EQ(p_args->extra, 22);

    // Runtime array value-initialization
    auto arr = std::make_unique<int[]>(4);
    for (size_t i = 0; i < 4; ++i) { CHECK_EQ(arr[i], 0); }

    // For-overwrite overloads
    auto ow_single = std::make_unique_for_overwrite<int>();
    *ow_single     = 77;
    CHECK_EQ(*ow_single, 77);

    auto ow_arr = std::make_unique_for_overwrite<int[]>(3);
    ow_arr[0]   = 1;
    ow_arr[1]   = 2;
    ow_arr[2]   = 3;
    CHECK_EQ(ow_arr[2], 3);

    // Known bound arrays are deleted ([unique.ptr.create]/5, 10)
    []<class T = int> {
        static_assert(!requires { std::make_unique<T[5]>(); });
        static_assert(!requires { std::make_unique<T[5]>(1, 2, 3); });
        static_assert(!requires { std::make_unique_for_overwrite<T[5]>(); });
    }();
}

// ============================================================================
// 20.4.1.6 Specialized algorithms
// ============================================================================

TEST(unique_ptr_special, swap_and_comparisons) {
    int* raw1 = new int(10);
    int* raw2 = new int(20);
    if (raw1 > raw2) std::swap(raw1, raw2);  // Ensure raw1 < raw2 in address order

    std::unique_ptr<int> p1(raw1);
    std::unique_ptr<int> p2(raw2);
    std::unique_ptr<int> p_null;

    // Free function swap
    std::swap(p1, p2);
    CHECK_EQ(p1.get(), raw2);
    CHECK_EQ(p2.get(), raw1);
    std::swap(p1, p2);

    // Cross-type comparison (Derived* vs Base*)
    std::unique_ptr<Derived> d(new Derived(1));
    std::unique_ptr<Base> b_null;
    CHECK_NE(d, b_null);
    CHECK_FALSE(d == b_null);

    // Ordering operators between unique_ptrs
    CHECK_TRUE(p1 == p1);
    CHECK_TRUE(p1 != p2);
    CHECK_TRUE(p1 < p2);
    CHECK_TRUE(p2 > p1);
    CHECK_TRUE(p1 <= p2);
    CHECK_TRUE(p1 <= p1);
    CHECK_TRUE(p2 >= p1);
    CHECK_TRUE(p2 >= p2);
    CHECK_TRUE((p1 <=> p2) == std::strong_ordering::less);
    CHECK_TRUE((p1 <=> p1) == std::strong_ordering::equal);

    // Comparisons against nullptr
    CHECK_TRUE(p_null == nullptr);
    CHECK_TRUE(nullptr == p_null);
    CHECK_TRUE(p1 != nullptr);
    CHECK_TRUE(nullptr != p1);

    CHECK_FALSE(p_null < nullptr);
    CHECK_FALSE(nullptr < p_null);
    CHECK_TRUE(p_null <= nullptr);
    CHECK_TRUE(nullptr <= p_null);
    CHECK_TRUE(p_null >= nullptr);
    CHECK_TRUE(nullptr >= p_null);

    CHECK_EQ((p1 < nullptr), std::less<int*>()(p1.get(), nullptr));
    CHECK_EQ((nullptr < p1), std::less<int*>()(nullptr, p1.get()));
    CHECK_EQ((p1 > nullptr), (nullptr < p1));
    CHECK_EQ((nullptr > p1), (p1 < nullptr));
    CHECK_EQ((p1 <= nullptr), !(nullptr < p1));
    CHECK_EQ((nullptr <= p1), !(p1 < nullptr));
    CHECK_EQ((p1 >= nullptr), !(p1 < nullptr));
    CHECK_EQ((nullptr >= p1), !(nullptr < p1));
    CHECK_TRUE((p_null <=> nullptr) == std::strong_ordering::equal);
    CHECK_TRUE((p1 <=> nullptr) != std::strong_ordering::equal);
}

// ============================================================================
// Constexpr Evaluation (C++23)
// ============================================================================

TEST(unique_ptr_constexpr, compile_time_evaluation) {
    static_assert(test_constexpr_unique_ptr());
    CHECK_TRUE(test_constexpr_unique_ptr());
}

TEST_MAIN()
