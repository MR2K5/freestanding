#pragma once

#include <atomic>
#include <cxxabi.h>

// Arch-specific entry points
extern "C" {

int abi::__cxa_guard_acquire(int* p) noexcept;
void abi::__cxa_guard_release(int* p) noexcept;
void abi::__cxa_guard_abort(int* p) noexcept;

[[nodiscard]] void* __get_thread_pointer() noexcept;
void __set_thread_pointer(void* ptr) noexcept;

}

void std::__cpu_atomic_wait(void const volatile* addr, void const* old, size_t size);
void std::__cpu_atomic_wake(void const volatile* addr, size_t size, bool all);
