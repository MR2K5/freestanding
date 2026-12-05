#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

enum class Syscall : size_t {
    read = 0,
    write,
    close,
    fstat,
    mmap,
    munmap,
    brk,
    mprotect,
    nanosleep,
    clock_gettime,
    exit,
    exit_group,
    getpid,
    futex,
    count_
};

intptr_t syscall_impl(
    intptr_t id, intptr_t n0 = 0, intptr_t n1 = 0, intptr_t n2 = 0, intptr_t n3 = 0,
    intptr_t n4 = 0, intptr_t n5 = 0
) noexcept;

#if defined(__x86_64__)

inline constexpr intptr_t syscall_table[static_cast<size_t>(Syscall::count_)] = {
    [static_cast<size_t>(Syscall::read)]          = 0,
    [static_cast<size_t>(Syscall::write)]         = 1,
    [static_cast<size_t>(Syscall::close)]         = 3,
    [static_cast<size_t>(Syscall::fstat)]         = 5,
    [static_cast<size_t>(Syscall::mmap)]          = 9,
    [static_cast<size_t>(Syscall::munmap)]        = 11,
    [static_cast<size_t>(Syscall::brk)]           = 12,
    [static_cast<size_t>(Syscall::mprotect)]      = 10,
    [static_cast<size_t>(Syscall::nanosleep)]     = 35,
    [static_cast<size_t>(Syscall::clock_gettime)] = 228,
    [static_cast<size_t>(Syscall::exit)]          = 60,
    [static_cast<size_t>(Syscall::exit_group)]    = 231,
    [static_cast<size_t>(Syscall::getpid)]        = 39,
    [static_cast<size_t>(Syscall::futex)]         = 202,
};

#elif defined(__i386__)

inline constexpr intptr_t syscall_table[static_cast<size_t>(Syscall::count_)] = {
    [static_cast<size_t>(Syscall::read)]          = 3,
    [static_cast<size_t>(Syscall::write)]         = 4,
    [static_cast<size_t>(Syscall::close)]         = 6,
    [static_cast<size_t>(Syscall::fstat)]         = 108,
    [static_cast<size_t>(Syscall::mmap)]          = 192,  // mmap2
    [static_cast<size_t>(Syscall::munmap)]        = 91,
    [static_cast<size_t>(Syscall::brk)]           = 45,
    [static_cast<size_t>(Syscall::mprotect)]      = 125,
    [static_cast<size_t>(Syscall::nanosleep)]     = 162,
    [static_cast<size_t>(Syscall::clock_gettime)] = 265,
    [static_cast<size_t>(Syscall::exit)]          = 1,
    [static_cast<size_t>(Syscall::exit_group)]    = 252,
    [static_cast<size_t>(Syscall::getpid)]        = 20,
    [static_cast<size_t>(Syscall::futex)]         = 240,
};

#elif defined(__arm__) || defined(__thumb__)

inline constexpr intptr_t syscall_table[static_cast<size_t>(Syscall::count_)] = {
    [static_cast<size_t>(Syscall::read)]          = 3,
    [static_cast<size_t>(Syscall::write)]         = 4,
    [static_cast<size_t>(Syscall::close)]         = 6,
    [static_cast<size_t>(Syscall::fstat)]         = 108,
    [static_cast<size_t>(Syscall::mmap)]          = 192,  // mmap2
    [static_cast<size_t>(Syscall::munmap)]        = 91,
    [static_cast<size_t>(Syscall::brk)]           = 45,
    [static_cast<size_t>(Syscall::mprotect)]      = 125,
    [static_cast<size_t>(Syscall::nanosleep)]     = 162,
    [static_cast<size_t>(Syscall::clock_gettime)] = 263,
    [static_cast<size_t>(Syscall::exit)]          = 1,
    [static_cast<size_t>(Syscall::exit_group)]    = 248,
    [static_cast<size_t>(Syscall::getpid)]        = 20,
    [static_cast<size_t>(Syscall::futex)]         = 240,
};

#elif defined(__aarch64__) || (defined(__riscv) && __riscv_xlen == 64)

inline constexpr intptr_t syscall_table[static_cast<size_t>(Syscall::count_)] = {
    [static_cast<size_t>(Syscall::read)]          = 63,
    [static_cast<size_t>(Syscall::write)]         = 64,
    [static_cast<size_t>(Syscall::close)]         = 57,
    [static_cast<size_t>(Syscall::fstat)]         = 80,  // newfstatat
    [static_cast<size_t>(Syscall::mmap)]          = 222,
    [static_cast<size_t>(Syscall::munmap)]        = 215,
    [static_cast<size_t>(Syscall::brk)]           = 214,
    [static_cast<size_t>(Syscall::mprotect)]      = 226,
    [static_cast<size_t>(Syscall::nanosleep)]     = 101,
    [static_cast<size_t>(Syscall::clock_gettime)] = 113,
    [static_cast<size_t>(Syscall::exit)]          = 93,
    [static_cast<size_t>(Syscall::exit_group)]    = 94,
    [static_cast<size_t>(Syscall::getpid)]        = 172,
    [static_cast<size_t>(Syscall::futex)]         = 98,
};

#elif defined(__riscv) && __riscv_xlen == 32

inline constexpr intptr_t syscall_table[static_cast<size_t>(Syscall::count_)] = {
    [static_cast<size_t>(Syscall::read)]          = 63,
    [static_cast<size_t>(Syscall::write)]         = 64,
    [static_cast<size_t>(Syscall::close)]         = 57,
    [static_cast<size_t>(Syscall::fstat)]         = 80,  // newfstatat
    [static_cast<size_t>(Syscall::mmap)]          = 222,
    [static_cast<size_t>(Syscall::munmap)]        = 215,
    [static_cast<size_t>(Syscall::brk)]           = 214,
    [static_cast<size_t>(Syscall::mprotect)]      = 226,
    [static_cast<size_t>(Syscall::nanosleep)]     = 407,  // nanosleep_time64
    [static_cast<size_t>(Syscall::clock_gettime)] = 403,  // clock_gettime64
    [static_cast<size_t>(Syscall::exit)]          = 93,
    [static_cast<size_t>(Syscall::exit_group)]    = 94,
    [static_cast<size_t>(Syscall::getpid)]        = 172,
    [static_cast<size_t>(Syscall::futex)]         = 422,  // futex_time64
};

#else

#  error "Unsupported architecture for Linux syscall table"

#endif

intptr_t syscall(Syscall id, auto... as) noexcept {
    return syscall_impl(syscall_table[std::to_underlying(id)], (intptr_t)(as)...);
}

#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
constinit extern int (*__vdso_clock_gettime)(int clock_id, struct timespec* tp) noexcept;