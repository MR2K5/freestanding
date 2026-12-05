#pragma once

#include <__type_info/type_info.hpp>
#include <cstddef>
#include <cstdint>

// #include <__rtti.hpp>

#include <unwind.h>

namespace std {
using terminate_handler = void (*)();
class type_info;
}  // namespace std

#ifdef __cplusplus
namespace __cxxabiv1 {
struct __class_type_info;

extern "C" {
#endif

#ifndef __arm__
int __cxa_guard_acquire(int64_t* p) noexcept;
void __cxa_guard_release(int64_t* p) noexcept;
void __cxa_guard_abort(int64_t* p) noexcept;
#else
int __cxa_guard_acquire(int* p) noexcept;
void __cxa_guard_release(int* p) noexcept;
void __cxa_guard_abort(int* p) noexcept;
#endif

[[noreturn]] void __cxa_pure_virtual() noexcept;
[[noreturn]] void __cxa_deleted_virtual() noexcept;

int __cxa_atexit(void (*)(void*), void*, void*) noexcept;
void __cxa_finalize(void* dso) noexcept;

void* __dynamic_cast(
    void const* sub, __class_type_info const* src, __class_type_info const* dst,
    std::ptrdiff_t src2dst_offset
) noexcept;

[[noreturn]] void __cxa_bad_cast();
[[noreturn]] void __cxa_bad_typeid();

#ifndef __arm__

struct __cxa_exception_base: _Unwind_Exception {
    __cxa_exception_base* next;
    uint32_t handler_count;
    bool rethrow;
    bool is_dependent;
    // bool is_forced;
    uint16_t saved_count;

    void* adjusted_ptr;
    intptr_t handler_value;
    uintptr_t landing_pad;
};

struct __cxa_exception: __cxa_exception_base {
    std::type_info const* exception_type;
    void (*dtor)(void*);

    uint32_t refcount;

    alignas(max_align_t) std::byte stored_exception[];
};

struct __cxa_dependent_exception: __cxa_exception_base {
    __cxa_exception* original;
};

void __cxa_increment_exception_refcount(__cxa_exception_base* exc) noexcept;
void __cxa_decrement_exception_refcount(__cxa_exception_base* exc) noexcept;

struct __cxa_eh_globals {
    __cxa_exception_base* caught_exceptions = nullptr;
    int uncaught_exceptions                 = 0;
};

constinit thread_local inline __cxa_eh_globals __cxa_globals{};

inline __cxa_eh_globals* __cxa_get_globals() noexcept {
    return &__cxa_globals;
}
inline __cxa_eh_globals* __cxa_get_globals_fast() noexcept {
    return &__cxa_globals;
}

void* __cxa_allocate_exception(size_t thrown_size);
void __cxa_free_exception(void* thrown) noexcept;

[[noreturn]] void __cxa_throw(void* thrown, std::type_info const* tinfo, void (*dest)(void*));
[[noreturn]] void __cxa_rethrow();

void* __cxa_get_exception_ptr(void* exception_obj) noexcept;
void* __cxa_begin_catch(void* exception_obj) noexcept;
void __cxa_end_catch() noexcept;

std::type_info const* __cxa_current_exception_type() noexcept;

#else

void* __cxa_allocate_exception(size_t sz);
void __cxa_free_exception(void* p) noexcept;
[[noreturn]] void __cxa_throw(void*, std::type_info const*, void (*dtor)(void*));
[[noreturn]] void __cxa_rethrow();
void* __cxa_begin_catch(_Unwind_Control_Block* ucpb) noexcept;
void* __cxa_get_exception_pointer(_Unwind_Control_Block* ucpb) noexcept;
void __cxa_end_catch() noexcept;

// Internal

bool __cxa_begin_cleanup(_Unwind_Control_Block* ucbp) noexcept;
[[noreturn]] void __cxa_end_cleanup() noexcept;

enum __cxa_type_match_result {
    ctm_failed                     = 0,
    ctm_succeeded                  = 1,
    ctm_succeeded_with_ptr_to_base = 2
};

__cxa_type_match_result __cxa_type_match(
    _Unwind_Control_Block* ucbp, std::type_info const* rttip, bool is_reference_type,
    void** matched_object
) noexcept;

[[noreturn]] void __cxa_call_terminate(_Unwind_Control_Block* ucbp) noexcept;

struct __cxa_exception {
    _Unwind_Control_Block ucb;
    std::type_info const* exceptionType;      // RTTI object describing the type of the exception
    void (*exceptionDestructor)(void*);       // Destructor for the exception object (may be NULL)
    std::terminate_handler terminateHandler;  // Handler in force after evaluating throw expr
    __cxa_exception* nextCaughtException;     // Chain of "currently caught" c++ exception objects
    uint32_t handlerCount;                    // Count of how many handlers this EO is "caught" in
    uint32_t refcount;
    alignas(std::max_align_t) std::byte exception[];
};

// TODO We might need __cxa_dependent_exception if we ever support multi-threded rethrow_exception

struct __cxa_eh_globals {
    uint32_t uncaught_exceptions        = 0;
    __cxa_exception* caught_exceptions  = nullptr;
    _Unwind_Control_Block* next_cleanup = nullptr;
};

// FIXME add thread_local
constinit /*thread_local*/ inline __cxa_eh_globals __cxa_globals{};

#endif

#ifdef __cplusplus
}

}  // namespace __cxxabiv1

namespace abi = __cxxabiv1;

#endif

#include <__rtti.hpp>
