#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <new>

namespace std {

inline constexpr size_t emergency_slot_size  = 256;
inline constexpr size_t emergency_slot_count = 8;

alignas(max_align_t) byte emergency_pool[emergency_slot_size * emergency_slot_count];

// 1 is free, 0 allocated
constinit inline atomic<uint32_t> free_slot_mask = (1u << emergency_slot_count) - 1;

inline void __emergency_free(void* p) noexcept {
    auto* byte_ptr   = static_cast<byte*>(p);
    auto* pool_start = emergency_pool;

    size_t offset = byte_ptr - pool_start;
    size_t idx    = offset / emergency_slot_size;
    free_slot_mask.store_or(1u << idx, memory_order::release);
}

[[gnu::malloc, gnu::alloc_size(1)]] inline void* __emergency_allocate(size_t n) noexcept {
    if (n > emergency_slot_size) return nullptr;

    auto current = free_slot_mask.load(memory_order::relaxed);

    while (current != 0) {
        int slot_idx     = std::countr_zero(current);
        uint32_t desired = current & ~(1u << slot_idx);

        if (free_slot_mask.compare_exchange_weak(
                current, desired, memory_order::acquire, memory_order::relaxed
            ))
            return emergency_pool + slot_idx * emergency_slot_size;
    }
    return nullptr;
}

inline bool __is_emergency_ptr(void* p) noexcept {
    return std::less_equal()(emergency_pool, (byte*)p)
        && std::less()((byte*)p, emergency_pool + emergency_slot_size * emergency_slot_count);
}

inline void* __allocate_with_emergency_fallback(size_t n) noexcept {
    auto p = ::operator new(n, std::nothrow);
    return p ? p : __emergency_allocate(n);
}

inline void free_with_emergency_fallback(void* p) noexcept {
    if (__is_emergency_ptr(p))
        __emergency_free(p);
    else
        ::operator delete(p);
}

}  // namespace std
