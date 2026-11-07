#include <atomic>
#include <cstdint>
#include <cxxabi.h>

namespace {

// Byte 0 is checked by compiler inline fast-path
constexpr uint64_t INITIALIZED_BIT = 0x1ull;

// High 32 bits used for synchronization / futex
constexpr uint64_t STATE_LOCKED  = 0x1ull << 32;
constexpr uint64_t STATE_WAITING = 0x2ull << 32;

}  // namespace

extern "C" {

int __cxa_guard_acquire(int64_t* p) noexcept {
    std::atomic_ref<uint64_t> guard(*reinterpret_cast<uint64_t*>(p));

    uint64_t val = guard.load(std::memory_order_acquire);

    while (true) {
        // 1. If already initialized, exit immediately
        if (val & INITIALIZED_BIT) { return 0; }

        // 2. If unlocked (upper bits == 0), try to claim the lock
        if ((val & (STATE_LOCKED | STATE_WAITING)) == 0) {
            uint64_t desired = val | STATE_LOCKED;
            if (guard.compare_exchange_weak(
                    val, desired, std::memory_order_acquire, std::memory_order_relaxed
                )) {
                return 1;  // Caller performs initialization
            }
            continue;  // Re-evaluate with updated 'val'
        }

        // 3. Already locked: promote to WAITING state if not already marked
        if ((val & STATE_WAITING) == 0) {
            uint64_t desired = (val & ~STATE_LOCKED) | STATE_WAITING;
            if (!guard.compare_exchange_weak(
                    val, desired, std::memory_order_relaxed, std::memory_order_relaxed
                )) {
                continue;
            }
            val = desired;
        }

        // 4. Block until notified
        guard.wait(val, std::memory_order_relaxed);
        val = guard.load(std::memory_order_acquire);
    }
}

void __cxa_guard_release(int64_t* p) noexcept {
    std::atomic_ref<uint64_t> guard(*reinterpret_cast<uint64_t*>(p));

    // Set byte 0 to 1 and clear the lock/wait states atomically
    uint64_t old = guard.exchange(INITIALIZED_BIT, std::memory_order_release);

    if (old & STATE_WAITING) { guard.notify_all(); }
}

void __cxa_guard_abort(int64_t* p) noexcept {
    std::atomic_ref<uint64_t> guard(*reinterpret_cast<uint64_t*>(p));

    // Clear lock without setting INITIALIZED_BIT so initialization can retry
    uint64_t old = guard.exchange(0, std::memory_order_release);

    if (old & STATE_WAITING) { guard.notify_all(); }
}

}  // extern "C"
