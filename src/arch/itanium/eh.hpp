#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <unwind.h>

extern "C" {

#ifdef __x86_64

struct alignas(max_align_t) _Unwind_Context {
    std::array<uint64_t, 17> regs{};

    uintptr_t cfa         = 0;
    std::byte const* lsda = nullptr;
    uintptr_t region_start;
    uintptr_t _;
};

static_assert(offsetof(_Unwind_Context, cfa) == 17 * 8);

#else
#  error Platform not yet supported
#endif
}
