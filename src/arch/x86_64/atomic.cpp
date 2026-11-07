#include <atomic>

void std::__cpu_atomic_wait(void const volatile*, void const*, size_t) {
    __builtin_ia32_pause();
}
void std::__cpu_atomic_wake(void const volatile*, size_t, bool) {}
