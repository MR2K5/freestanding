#include <memory>
#include <cstddef>

#include "tests.hpp"

namespace {

struct TestException {};

// Fixed-capacity buffer to record destruction order without heap allocations
template<class T, std::size_t Capacity = 32>
struct FixedList {
    T buffer[Capacity]{};
    std::size_t count{0};

    void push_back(T val) noexcept {
        if (count < Capacity) {
            buffer[count++] = val;
        }
    }

    void clear() noexcept {
        count = 0;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return count;
    }

    T operator[](std::size_t idx) const noexcept {
        return buffer[idx];
    }

    T& operator[](std::size_t idx) noexcept {
        return buffer[idx];
    }
};

// =============================================================================
// Lifetime and Destruction-Order Tracker
// =============================================================================
struct Tracker {
    inline static int default_ctors = 0;
    inline static int copy_ctors = 0;
    inline static int move_ctors = 0;
    inline static int dtors = 0;
    inline static int active_instances = 0;
    inline static FixedList<int> destruction_order;

    int id{-1};
    int value{0};

    static void reset() noexcept {
        default_ctors = 0;
        copy_ctors = 0;
        move_ctors = 0;
        dtors = 0;
        active_instances = 0;
        destruction_order.clear();
    }

    Tracker() noexcept : id(-1), value(0) {
        ++default_ctors;
        ++active_instances;
    }

    explicit Tracker(int id_val, int val = 0) noexcept : id(id_val), value(val) {
        ++default_ctors;
        ++active_instances;
    }

    Tracker(const Tracker& other) noexcept : id(other.id), value(other.value) {
        ++copy_ctors;
        ++active_instances;
    }

    Tracker(Tracker&& other) noexcept : id(other.id), value(other.value) {
        other.id = -1;
        ++move_ctors;
        ++active_instances;
    }

    ~Tracker() noexcept {
        destruction_order.push_back(id);
        ++dtors;
        --active_instances;
    }
};

// =============================================================================
// Fault-Injection Type (Throws on N-th Monitored Construction)
// =============================================================================
struct ThrowOnNth {
    struct SourceInitTag {};

    inline static int active_instances = 0;
    inline static int construct_count = 0;
    inline static int trigger_index = -1;
    inline static FixedList<int> destruction_order;

    int id{-1};
    bool monitored{true};

    // Arm the trigger for the next monitored operations
    static void arm(int n) noexcept {
        trigger_index = n;
        construct_count = 0;
        destruction_order.clear();
    }

    static void disarm() noexcept {
        trigger_index = -1;
        construct_count = 0;
    }

    // Factory for unmonitored source objects that must never throw during setup
    static ThrowOnNth source(int id_val) noexcept {
        return ThrowOnNth(id_val, SourceInitTag{});
    }

    // Monitored default ctor (uninitialized_default/value_construct)
    ThrowOnNth() : id(construct_count) {
        check_and_count();
    }

    // Monitored copy ctor (uninitialized_copy / fill)
    ThrowOnNth(const ThrowOnNth& other) : id(other.id) {
        check_and_count();
    }

    // Monitored move ctor (uninitialized_move)
    ThrowOnNth(ThrowOnNth&& other) noexcept(false) : id(other.id) {
        check_and_count();
    }

    ~ThrowOnNth() noexcept {
        if (monitored) {
            destruction_order.push_back(id);
        }
        --active_instances;
    }

private:
    // Private unmonitored constructor used exclusively by source()
    explicit ThrowOnNth(int id_val, SourceInitTag) noexcept 
        : id(id_val), monitored(false) 
    {
        ++active_instances;
    }

    void check_and_count() {
        if (trigger_index >= 0 && construct_count == trigger_index) {
            throw TestException{};
        }
        ++construct_count;
        ++active_instances;
    }
};

template<class T, std::size_t N>
struct RawBuffer {
    alignas(T) std::byte storage[sizeof(T) * N];

    T* data() noexcept {
        return reinterpret_cast<T*>(storage);
    }
};

} // namespace

// =============================================================================
// 1. std::ranges::uninitialized_copy & uninitialized_copy_n
// =============================================================================

TEST(ranges_uninitialized_copy, iterator_pairs_constructs_and_returns_result) {
    Tracker::reset();
    Tracker src[3] = {Tracker{0, 10}, Tracker{1, 20}, Tracker{2, 30}};
    Tracker::reset();

    RawBuffer<Tracker, 3> dst;
    auto res = std::ranges::uninitialized_copy(src, src + 3, dst.data(), dst.data() + 3);

    CHECK_EQ(res.in, src + 3);
    CHECK_EQ(res.out, dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 3);
    CHECK_EQ(Tracker::copy_ctors, 3);
    CHECK_EQ(dst.data()[0].value, 10);
    CHECK_EQ(dst.data()[1].value, 20);
    CHECK_EQ(dst.data()[2].value, 30);

    std::ranges::destroy(dst.data(), dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST(ranges_uninitialized_copy, range_overload_respects_bounded_destination) {
    Tracker::reset();
    Tracker src[4] = {Tracker{0, 100}, Tracker{1, 200}, Tracker{2, 300}, Tracker{3, 400}};
    Tracker::reset();

    RawBuffer<Tracker, 2> dst;
    auto res = std::ranges::uninitialized_copy(src, src + 4, dst.data(), dst.data() + 2);

    CHECK_EQ(res.in, src + 2);
    CHECK_EQ(res.out, dst.data() + 2);
    CHECK_EQ(Tracker::active_instances, 2);
    CHECK_EQ(dst.data()[0].value, 100);
    CHECK_EQ(dst.data()[1].value, 200);

    std::ranges::destroy(dst.data(), dst.data() + 2);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST(ranges_uninitialized_copy, exception_destroys) {
    ThrowOnNth::disarm();
    ThrowOnNth src[4] = {
        ThrowOnNth::source(0),
        ThrowOnNth::source(1),
        ThrowOnNth::source(2),
        ThrowOnNth::source(3)
    };
    RawBuffer<ThrowOnNth, 4> dst;

    // Fail when copying the 3rd element into destination (index 2)
    ThrowOnNth::arm(2);

    bool caught = false;
    try {
        std::ranges::uninitialized_copy(src, src + 4, dst.data(), dst.data() + 4);
    } catch (const TestException&) {
        caught = true;
    }

    CHECK_TRUE(caught);
    // 4 source elements remain alive; the 2 constructed destination elements were rolled back
    CHECK_EQ(ThrowOnNth::active_instances, 4);
    CHECK_EQ(ThrowOnNth::destruction_order.size(), 2u);

    ThrowOnNth::disarm();
}

TEST(ranges_uninitialized_copy_n, exact_count_copies) {
    Tracker::reset();
    Tracker src[4] = {Tracker{0, 5}, Tracker{1, 6}, Tracker{2, 7}, Tracker{3, 8}};
    Tracker::reset();

    RawBuffer<Tracker, 4> dst;
    auto res = std::ranges::uninitialized_copy_n(src, 2, dst.data(), dst.data() + 4);

    CHECK_EQ(res.in, src + 2);
    CHECK_EQ(res.out, dst.data() + 2);
    CHECK_EQ(Tracker::active_instances, 2);
    CHECK_EQ(Tracker::copy_ctors, 2);
    CHECK_EQ(dst.data()[0].value, 5);
    CHECK_EQ(dst.data()[1].value, 6);

    std::ranges::destroy_n(dst.data(), 2);
    CHECK_EQ(Tracker::active_instances, 0);
}

// =============================================================================
// 2. std::ranges::uninitialized_fill & uninitialized_fill_n
// =============================================================================

TEST(ranges_uninitialized_fill, fills_range_and_returns_end_iterator) {
    Tracker::reset();
    Tracker proto{99, 42};
    Tracker::reset();

    RawBuffer<Tracker, 4> dst;
    Tracker* out = std::ranges::uninitialized_fill(dst.data(), dst.data() + 4, proto);

    CHECK_EQ(out, dst.data() + 4);
    CHECK_EQ(Tracker::active_instances, 4);
    CHECK_EQ(Tracker::copy_ctors, 4);
    for (int i = 0; i < 4; ++i) {
        CHECK_EQ(dst.data()[i].value, 42);
        CHECK_EQ(dst.data()[i].id, 99);
    }

    std::ranges::destroy(dst.data(), dst.data() + 4);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST(ranges_uninitialized_fill, exception_rollbacks_constructed_prefix) {
    ThrowOnNth::disarm();
    ThrowOnNth proto = ThrowOnNth::source(42);
    RawBuffer<ThrowOnNth, 5> dst;

    // Fail on the 4th element constructed into dst (index 3)
    ThrowOnNth::arm(3);

    bool caught = false;
    try {
        std::ranges::uninitialized_fill(dst.data(), dst.data() + 5, proto);
    } catch (const TestException&) {
        caught = true;
    }

    CHECK_TRUE(caught);
    // Only prototype remains alive
    CHECK_EQ(ThrowOnNth::active_instances, 1);
    CHECK_EQ(ThrowOnNth::destruction_order.size(), 3u);

    ThrowOnNth::disarm();
}

TEST(ranges_uninitialized_fill_n, handles_zero_and_positive_counts) {
    Tracker::reset();
    Tracker proto{1, 100};
    Tracker::reset();

    RawBuffer<Tracker, 3> dst;
    // Zero count: no-op
    Tracker* out0 = std::ranges::uninitialized_fill_n(dst.data(), 0, proto);
    CHECK_EQ(out0, dst.data());
    CHECK_EQ(Tracker::active_instances, 0);

    // Count = 3
    Tracker* out3 = std::ranges::uninitialized_fill_n(dst.data(), 3, proto);
    CHECK_EQ(out3, dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 3);

    std::ranges::destroy_n(dst.data(), 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

// =============================================================================
// 3. std::ranges::uninitialized_move & uninitialized_move_n
// =============================================================================

TEST(ranges_uninitialized_move, moves_elements_and_poisons_source) {
    Tracker::reset();
    Tracker src[3] = {Tracker{0, 10}, Tracker{1, 20}, Tracker{2, 30}};
    Tracker::reset();

    RawBuffer<Tracker, 3> dst;
    auto res = std::ranges::uninitialized_move(src, src + 3, dst.data(), dst.data() + 3);

    CHECK_EQ(res.in, src + 3);
    CHECK_EQ(res.out, dst.data() + 3);
    CHECK_EQ(Tracker::move_ctors, 3);
    CHECK_EQ(Tracker::copy_ctors, 0);

    for (int i = 0; i < 3; ++i) {
        CHECK_EQ(src[i].id, -1);
        CHECK_EQ(dst.data()[i].id, i);
    }

    std::ranges::destroy(dst.data(), dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST(ranges_uninitialized_move, stops_at_destination_sentinel) {
    Tracker::reset();
    Tracker src[4] = {Tracker{0, 10}, Tracker{1, 20}, Tracker{2, 30}, Tracker{3, 40}};
    Tracker::reset();

    RawBuffer<Tracker, 2> dst;
    auto res = std::ranges::uninitialized_move(src, src + 4, dst.data(), dst.data() + 2);

    CHECK_EQ(res.in, src + 2);
    CHECK_EQ(res.out, dst.data() + 2);
    CHECK_EQ(Tracker::move_ctors, 2);

    CHECK_EQ(src[0].id, -1);
    CHECK_EQ(src[1].id, -1);
    CHECK_EQ(src[2].id, 2); // Untouched
    CHECK_EQ(src[3].id, 3); // Untouched

    std::ranges::destroy(dst.data(), dst.data() + 2);
}

TEST(ranges_uninitialized_move, exception_destroys_allocated_prefix) {
    ThrowOnNth::disarm();
    ThrowOnNth src[4] = {
        ThrowOnNth::source(10),
        ThrowOnNth::source(20),
        ThrowOnNth::source(30),
        ThrowOnNth::source(40)
    };
    RawBuffer<ThrowOnNth, 4> dst;

    // Fail during the 2nd move into dst (index 1)
    ThrowOnNth::arm(1);

    bool caught = false;
    try {
        std::ranges::uninitialized_move(src, src + 4, dst.data(), dst.data() + 4);
    } catch (const TestException&) {
        caught = true;
    }

    CHECK_TRUE(caught);
    // Destination element 0 was constructed, then rolled back
    CHECK_EQ(ThrowOnNth::destruction_order.size(), 1u);
    CHECK_EQ(ThrowOnNth::destruction_order[0], 10);
    // 4 source elements remain
    CHECK_EQ(ThrowOnNth::active_instances, 4);

    ThrowOnNth::disarm();
}

TEST(ranges_uninitialized_move_n, exact_n_moves) {
    Tracker::reset();
    Tracker src[4] = {Tracker{0, 1}, Tracker{1, 2}, Tracker{2, 3}, Tracker{3, 4}};
    Tracker::reset();

    RawBuffer<Tracker, 4> dst;
    auto res = std::ranges::uninitialized_move_n(src, 3, dst.data(), dst.data() + 4);

    CHECK_EQ(res.in, src + 3);
    CHECK_EQ(res.out, dst.data() + 3);
    CHECK_EQ(Tracker::move_ctors, 3);

    std::ranges::destroy_n(dst.data(), 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

// =============================================================================
// 4. std::ranges::uninitialized_default_construct & default_construct_n
// =============================================================================

TEST(ranges_uninitialized_default_construct, invokes_default_constructor) {
    Tracker::reset();
    RawBuffer<Tracker, 3> dst;

    Tracker* out = std::ranges::uninitialized_default_construct(dst.data(), dst.data() + 3);

    CHECK_EQ(out, dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 3);
    CHECK_EQ(Tracker::default_ctors, 3);

    std::ranges::destroy(dst.data(), dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST(ranges_uninitialized_default_construct, exception_rolls_back_partial_construction) {
    ThrowOnNth::disarm();
    RawBuffer<ThrowOnNth, 4> dst;

    // Fail on 3rd construction (index 2)
    ThrowOnNth::arm(2);

    bool caught = false;
    try {
        std::ranges::uninitialized_default_construct(dst.data(), dst.data() + 4);
    } catch (const TestException&) {
        caught = true;
    }

    CHECK_TRUE(caught);
    CHECK_EQ(ThrowOnNth::active_instances, 0);
    CHECK_EQ(ThrowOnNth::destruction_order.size(), 2u);

    ThrowOnNth::disarm();
}

TEST(ranges_uninitialized_default_construct_n, constructs_exact_count) {
    Tracker::reset();
    RawBuffer<Tracker, 4> dst;

    Tracker* out = std::ranges::uninitialized_default_construct_n(dst.data(), 2);

    CHECK_EQ(out, dst.data() + 2);
    CHECK_EQ(Tracker::active_instances, 2);
    CHECK_EQ(Tracker::default_ctors, 2);

    std::ranges::destroy_n(dst.data(), 2);
    CHECK_EQ(Tracker::active_instances, 0);
}

// =============================================================================
// 5. std::ranges::uninitialized_value_construct & value_construct_n
// =============================================================================

TEST(ranges_uninitialized_value_construct, zero_initializes_scalars) {
    RawBuffer<int, 4> dst;
    for (std::size_t i = 0; i < sizeof(dst.storage); ++i) {
        dst.storage[i] = std::byte{0xEE};
    }

    int* out = std::ranges::uninitialized_value_construct(dst.data(), dst.data() + 4);

    CHECK_EQ(out, dst.data() + 4);
    for (int i = 0; i < 4; ++i) {
        CHECK_EQ(dst.data()[i], 0);
    }
}

TEST(ranges_uninitialized_value_construct_n, constructs_exact_count) {
    Tracker::reset();
    RawBuffer<Tracker, 5> dst;

    Tracker* out = std::ranges::uninitialized_value_construct_n(dst.data(), 3);

    CHECK_EQ(out, dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 3);
    CHECK_EQ(Tracker::default_ctors, 3);

    std::ranges::destroy_n(dst.data(), 3);
    CHECK_EQ(Tracker::active_instances, 0);
}

// =============================================================================
// 6. std::ranges::destroy & destroy_n
// =============================================================================

TEST(ranges_destroy, runs_destructors_and_returns_sentinel) {
    Tracker::reset();
    RawBuffer<Tracker, 3> dst;
    std::ranges::uninitialized_default_construct(dst.data(), dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 3);

    Tracker* out = std::ranges::destroy(dst.data(), dst.data() + 3);

    CHECK_EQ(out, dst.data() + 3);
    CHECK_EQ(Tracker::active_instances, 0);
    CHECK_EQ(Tracker::dtors, 3);
}

TEST(ranges_destroy_n, runs_n_destructors) {
    Tracker::reset();
    RawBuffer<Tracker, 4> dst;
    std::ranges::uninitialized_default_construct_n(dst.data(), 4);
    CHECK_EQ(Tracker::active_instances, 4);

    Tracker* out = std::ranges::destroy_n(dst.data(), 2);

    CHECK_EQ(out, dst.data() + 2);
    CHECK_EQ(Tracker::active_instances, 2);
    CHECK_EQ(Tracker::dtors, 2);

    std::ranges::destroy(dst.data() + 2, dst.data() + 4);
    CHECK_EQ(Tracker::active_instances, 0);
}

TEST_MAIN()