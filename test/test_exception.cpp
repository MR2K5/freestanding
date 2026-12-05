#include "tests.hpp"
#include "unwind.h"
#include <exception>
#include <utility>

namespace {

struct ExTracker {
    static inline int constructs   = 0;
    static inline int copies       = 0;
    static inline int moves        = 0;
    static inline int destructions = 0;

    static void reset() noexcept {
        constructs   = 0;
        copies       = 0;
        moves        = 0;
        destructions = 0;
    }

    static int alive_count() noexcept { return (constructs + copies + moves) - destructions; }

    int id;
    int payload;

    explicit ExTracker(int id_ = 0, int payload_ = 0) noexcept: id(id_), payload(payload_) {
        ++constructs;
    }

    ExTracker(ExTracker const& o) noexcept: id(o.id), payload(o.payload) { ++copies; }

    ExTracker(ExTracker&& o) noexcept: id(o.id), payload(o.payload) {
        ++moves;
        o.id = -1;
    }

    ~ExTracker() noexcept { ++destructions; }
};

struct OuterEx {
    int id;
};

struct InnerEx {
    int id;
};

}  // namespace

TEST(Exception_Rethrow, PreservesObjectIdentityAndAddress_Strict) {
    ExTracker::reset();
    void* original_addr = nullptr;

    bool inner_catch_ran   = false;
    bool outer_catch_ran   = false;
    bool wrong_handler_ran = false;
    bool inner_fallthrough = false;
    bool outer_fallthrough = false;

    try {
        try {
            throw ExTracker(1, 100);
            inner_fallthrough = true;
        } catch (ExTracker& e) {
            inner_catch_ran = true;
            original_addr   = &e;
            e.payload       = 200;  // Mutate in-place
            CHECK_EQ(ExTracker::destructions, 0);
            throw;  // __cxa_rethrow
            inner_fallthrough = true;
        } catch (...) { wrong_handler_ran = true; }
    } catch (ExTracker& e) {
        outer_catch_ran = true;
        // Rethrown object must be the EXACT same memory instance
        CHECK_EQ(&e, original_addr);
        CHECK_EQ(e.payload, 200);
        CHECK_EQ(ExTracker::destructions, 0);
    } catch (...) { wrong_handler_ran = true; }

    CHECK_EQ(inner_fallthrough, false);
    CHECK_EQ(outer_fallthrough, false);
    CHECK_EQ(wrong_handler_ran, false);
    CHECK_EQ(inner_catch_ran, true);
    CHECK_EQ(outer_catch_ran, true);

    // Must be destroyed only when the outermost catch exits
    CHECK_EQ(ExTracker::alive_count(), 0);
    CHECK_GE(ExTracker::destructions, 1);
}

TEST(Exception_Rethrow, MultiLevelChainedRethrow_Strict) {
    ExTracker::reset();
    int catch_depth        = 0;
    bool wrong_handler_ran = false;
    bool fallthrough       = false;

    try {
        try {
            try {
                throw ExTracker(42, 999);
                fallthrough = true;
            } catch (ExTracker const& e) {
                if (e.id == 42 && catch_depth == 0) { catch_depth = 1; }
                throw;
                fallthrough = true;
            } catch (...) { wrong_handler_ran = true; }
        } catch (ExTracker const& e) {
            if (e.id == 42 && catch_depth == 1) { catch_depth = 2; }
            throw;
            fallthrough = true;
        } catch (...) { wrong_handler_ran = true; }
    } catch (ExTracker const& e) {
        if (e.id == 42 && catch_depth == 2) { catch_depth = 3; }
        CHECK_EQ(e.id, 42);
        CHECK_EQ(ExTracker::destructions, 0);
    } catch (...) { wrong_handler_ran = true; }

    CHECK_EQ(fallthrough, false);
    CHECK_EQ(wrong_handler_ran, false);
    CHECK_EQ(catch_depth, 3);
    CHECK_EQ(ExTracker::alive_count(), 0);
}

TEST(Exception_Nested, CatchInnerWithoutDisturbingOuter) {
    ExTracker::reset();

    try {
        throw ExTracker(1, 111);  // Outer exception
    } catch (ExTracker const& outer) {
        CHECK_EQ(outer.id, 1);
        CHECK_EQ(ExTracker::alive_count(), 1);

        // While outer is active in __cxa_begin_catch, throw and catch an inner exception
        try {
            throw ExTracker(2, 222);  // Inner exception
        } catch (ExTracker const& inner) {
            CHECK_EQ(inner.id, 2);
            // Both outer and inner must be alive simultaneously on the thread's exception stack
            CHECK_EQ(ExTracker::alive_count(), 2);
        }

        // Inner catch finished: inner exception destroyed, outer must STILL be valid
        CHECK_EQ(ExTracker::alive_count(), 1);
        CHECK_EQ(outer.id, 1);
    }

    // Both now destroyed
    CHECK_EQ(ExTracker::alive_count(), 0);
}

// Force Clang/GCC to generate complex DWARF CFI with frame-pointer switching
// and variable stack realignment (DW_CFA_def_cfa_register).
[[gnu::noinline]] void cfi_stress_alloca_and_rethrow(int depth, bool& catch_flag, void*& out_addr) {
    // 1. Force extreme alignment to trigger stack realignment prologues
    alignas(64) volatile char aligned_buf[128];
    aligned_buf[0] = 0x5A;

    // 2. Force dynamic alloca to prevent fixed rsp/rbp offsets
    void volatile* dyn_mem                  = __builtin_alloca(32 + (depth * 16));
    static_cast<char volatile*>(dyn_mem)[0] = 0x3C;

    try {
        if (depth == 0) {
            throw ExTracker(77, 777);
        } else {
            cfi_stress_alloca_and_rethrow(depth - 1, catch_flag, out_addr);
        }
    } catch (ExTracker& e) {
        catch_flag  = true;
        out_addr    = &e;
        e.payload  += 10;

        // Assert stack integrity around the alloca before rethrowing
        CHECK_EQ(aligned_buf[0], 0x5A);
        CHECK_EQ(static_cast<char volatile*>(dyn_mem)[0], 0x3C);

        throw;  // __cxa_rethrow from a dynamic frame
    }
}

// This function intentionally clobbers and preserves all callee-saved registers.
// If the unwinder mishandles DW_CFA_offset for any register, the caller's values corrupt.
[[gnu::noinline]] void cfi_stress_callee_saved_regs_and_rethrow(void*& out_addr) {
    register uint64_t r12_val asm("r12") = 0x1212121212121212ULL;
    register uint64_t r13_val asm("r13") = 0x1313131313131313ULL;
    register uint64_t r14_val asm("r14") = 0x1414141414141414ULL;
    register uint64_t r15_val asm("r15") = 0x1515151515151515ULL;
    register uint64_t rbx_val asm("rbx") = 0xBBBBBBBBBBBBBBBBULL;

    // Use them in inline asm to force compiler to spill them to stack with CFI notes
    asm volatile("" : "+r"(r12_val), "+r"(r13_val), "+r"(r14_val), "+r"(r15_val), "+r"(rbx_val));

    try {
        throw ExTracker(88, 888);
    } catch (ExTracker& e) {
        out_addr = &e;
        // Verify local register values before rethrow
        CHECK_EQ(r12_val, 0x1212121212121212ULL);
        CHECK_EQ(r13_val, 0x1313131313131313ULL);
        CHECK_EQ(r14_val, 0x1414141414141414ULL);
        CHECK_EQ(r15_val, 0x1515151515151515ULL);
        CHECK_EQ(rbx_val, 0xBBBBBBBBBBBBBBBBULL);
        throw;
    }

    asm volatile("" : "+r"(r12_val), "+r"(r13_val), "+r"(r14_val), "+r"(r15_val), "+r"(rbx_val));
}

TEST(Exception_Rethrow_CFI, PreservesCalleeSavedRegistersAcrossRethrow) {
    ExTracker::reset();
    void* tracked_addr = nullptr;

    // Initialize canary values in outer frame
    register uint64_t canary_r12 asm("r12") = 0xAAAAAAAAAAAAAAAAULL;
    register uint64_t canary_r13 asm("r13") = 0xBBBBBBBBBBBBBBBBULL;
    register uint64_t canary_r14 asm("r14") = 0xCCCCCCCCCCCCCCCCULL;
    register uint64_t canary_r15 asm("r15") = 0xDDDDDDDDDDDDDDDDULL;
    register uint64_t canary_rbx asm("rbx") = 0xEEEEEEEEEEEEEEEEULL;

    asm volatile(""
                 : "+r"(canary_r12), "+r"(canary_r13), "+r"(canary_r14), "+r"(canary_r15),
                   "+r"(canary_rbx));

    bool handler_ran = false;

    try {
        cfi_stress_callee_saved_regs_and_rethrow(tracked_addr);
    } catch (ExTracker const& e) {
        handler_ran = true;
        CHECK_EQ(&e, tracked_addr);
        CHECK_EQ(e.id, 88);

        // Verify that unwinding through the rethrow restored the caller's registers intact
        CHECK_EQ(canary_r12, 0xAAAAAAAAAAAAAAAAULL);
        CHECK_EQ(canary_r13, 0xBBBBBBBBBBBBBBBBULL);
        CHECK_EQ(canary_r14, 0xCCCCCCCCCCCCCCCCULL);
        CHECK_EQ(canary_r15, 0xDDDDDDDDDDDDDDDDULL);
        CHECK_EQ(canary_rbx, 0xEEEEEEEEEEEEEEEEULL);
    }

    CHECK_EQ(handler_ran, true);
    CHECK_EQ(ExTracker::alive_count(), 0);

    asm volatile(""
                 : "+r"(canary_r12), "+r"(canary_r13), "+r"(canary_r14), "+r"(canary_r15),
                   "+r"(canary_rbx));
}

namespace {
// inline bool g_terminate_called = false;
// [[noreturn]] void custom_terminate_handler() noexcept {
//     g_terminate_called = true;
//     // In a test framework, we jump or exit safely rather than halting the CPU
//     // using longjmp, siglongjmp, or a direct freestanding sys_exit test return.
//     throw InnerEx{9999};  // Or abort via your framework's test recovery logic
// }
}  // namespace

// struct ExplodingDestructor {
//     ~ExplodingDestructor() noexcept(false) {
//         // Throwing while unwinding MUST trigger std::terminate
//         throw InnerEx{666};
//     }
// };

// [[gnu::noinline]] void trigger_double_fault_unwind() {
//     ExplodingDestructor bomb;
//     throw ExTracker(1, 1);  // Unwinds through 'bomb'
// }

// TEST(Exception_Unwind_CFI, DoubleFaultInvokesTerminate) {
//     ExTracker::reset();
//     auto old_handler   = std::set_terminate(custom_terminate_handler);
//     g_terminate_called = false;

//     try {
//         try {
//             trigger_double_fault_unwind();
//         } catch (...) {
//             // Handled via terminate jump
//         }
//     } catch (InnerEx const&) {
//         // Caught the escape from terminate handler
//     }

//     std::set_terminate(old_handler);
//     CHECK_EQ(g_terminate_called, true);
// }

TEST(Exception_Rethrow_CFI, DynamicRealignedFrameRethrow) {
    ExTracker::reset();
    bool catch_ran    = false;
    void* caught_addr = nullptr;
    bool outer_ran    = false;

    try {
        cfi_stress_alloca_and_rethrow(2, catch_ran, caught_addr);
    } catch (ExTracker const& e) {
        outer_ran = true;
        CHECK_EQ(&e, caught_addr);
        // Original 777 + (3 nested catches * 10) = 807
        CHECK_EQ(e.payload, 807);
        CHECK_EQ(ExTracker::destructions, 0);
    }

    CHECK_EQ(catch_ran, true);
    CHECK_EQ(outer_ran, true);
    CHECK_EQ(ExTracker::alive_count(), 0);
    CHECK_GE(ExTracker::destructions, 1);
}

TEST(Exception_Nested, RethrowOuterAfterInnerCompleted) {
    ExTracker::reset();
    void* outer_addr = nullptr;

    try {
        try {
            throw ExTracker(10, 500);
        } catch (ExTracker& outer) {
            outer_addr = &outer;

            // Run an entirely separate throw/catch sequence inside
            try {
                throw InnerEx{99};
            } catch (InnerEx const& in) { CHECK_EQ(in.id, 99); }

            // Verify the runtime's caughtExceptions stack correctly popped InnerEx
            // and restored Outer as the top-of-stack for throw;
            throw;  // Must rethrow ExTracker(10), NOT InnerEx
        }
    } catch (ExTracker const& rethrown) {
        CHECK_EQ(&rethrown, outer_addr);
        CHECK_EQ(rethrown.id, 10);
    }

    CHECK_EQ(ExTracker::alive_count(), 0);
}

TEST(Exception_Nested, UnwindOutOfCatchBlockCleansUpOuter) {
    // ABI CRITICAL TEST:
    // If an exception is thrown inside a catch block and ESCAPES it,
    // the unwinder must execute the cleanup landing pad for the catch block
    // to call __cxa_end_catch for the outer exception!
    ExTracker::reset();

    try {
        try {
            throw ExTracker(1, 100);  // Outer
        } catch (ExTracker const&) {
            CHECK_EQ(ExTracker::alive_count(), 1);
            throw InnerEx{777};  // Escapes Outer's catch block!
        }
    } catch (InnerEx const& in) {
        CHECK_EQ(in.id, 777);
        // Outer exception (ExTracker) MUST have been destroyed during Phase 2 unwinding
        CHECK_EQ(ExTracker::alive_count(), 0);
    }

    CHECK_EQ(ExTracker::alive_count(), 0);
}

TEST(Exception_ExceptionPtr, EscapeCatchBlockAndRethrowLater) {
    ExTracker::reset();
    std::exception_ptr saved_ptr;

    try {
        throw ExTracker(7, 700);
    } catch (...) {
        saved_ptr = std::current_exception();
        CHECK_NE(saved_ptr, nullptr);
        // Catch block ends here (__cxa_end_catch), but refcount is > 0, so payload MUST stay alive
    }

    // Outside the catch block: must NOT be destroyed yet
    CHECK_EQ(ExTracker::alive_count(), 1);

    // Rethrow outside original context
    try {
        std::rethrow_exception(saved_ptr);
    } catch (ExTracker const& e) {
        CHECK_EQ(e.id, 7);
        CHECK_EQ(e.payload, 700);
    }

    // Catch exited, but saved_ptr still holds a reference
    CHECK_EQ(ExTracker::alive_count(), 1);

    // Dropping the last exception_ptr must destroy the exception object
    saved_ptr = nullptr;
    CHECK_EQ(ExTracker::alive_count(), 0);
}

TEST(Exception_ExceptionPtr, MultipleRethrowsOfSameInstance) {
    ExTracker::reset();
    std::exception_ptr ptr;

    try {
        throw ExTracker(42, 1234);
    } catch (...) { ptr = std::current_exception(); }

    CHECK_EQ(ExTracker::alive_count(), 1);

    // Rethrow the exact same exception_ptr 5 times consecutively
    for (int i = 0; i < 5; ++i) {
        try {
            std::rethrow_exception(ptr);
        } catch (ExTracker const& e) {
            CHECK_EQ(e.id, 42);
            CHECK_EQ(e.payload, 1234);
            // Payload must remain alive across each iteration
            CHECK_EQ(ExTracker::alive_count(), 1);
        }
    }

    // Still alive because 'ptr' holds the reference
    CHECK_EQ(ExTracker::alive_count(), 1);

    ptr = nullptr;
    // Now destroyed exactly once
    CHECK_EQ(ExTracker::alive_count(), 0);
    CHECK_EQ(ExTracker::destructions, 1);
}

TEST(Exception_ExceptionPtr, MultipleSharedHandlesLifetime) {
    ExTracker::reset();
    std::exception_ptr p1;
    std::exception_ptr p2;
    std::exception_ptr p3;

    try {
        throw ExTracker(99, 888);
    } catch (...) {
        p1 = std::current_exception();
        p2 = p1;  // Copy handle (increments __cxa_refcounted_exception refcount)
        p3 = p2;
    }

    CHECK_EQ(ExTracker::alive_count(), 1);

    p1 = nullptr;
    CHECK_EQ(ExTracker::alive_count(), 1);  // p2 and p3 still hold it

    p2 = nullptr;
    CHECK_EQ(ExTracker::alive_count(), 1);  // p3 still holds it

    // Rethrow through p3
    try {
        std::rethrow_exception(p3);
    } catch (ExTracker const& e) { CHECK_EQ(e.id, 99); }

    p3 = nullptr;  // Final handle cleared
    CHECK_EQ(ExTracker::alive_count(), 0);
    CHECK_EQ(ExTracker::destructions, 1);
}

TEST(Exception_ExceptionPtr, MakeExceptionPtr) {
    ExTracker::reset();

    {
        // std::make_exception_ptr builds the __cxa_refcounted_exception directly
        std::exception_ptr p = std::make_exception_ptr(ExTracker(5, 55));
        CHECK_EQ(ExTracker::alive_count(), 1);

        try {
            std::rethrow_exception(p);
        } catch (ExTracker const& e) {
            CHECK_EQ(e.id, 5);
            CHECK_EQ(e.payload, 55);
        }

        CHECK_EQ(ExTracker::alive_count(), 1);
    }  // p goes out of scope here

    CHECK_EQ(ExTracker::alive_count(), 0);
}

TEST(Exception_ExceptionPtr, CurrentExceptionInNestedCatches) {
    std::exception_ptr outer_ptr;
    std::exception_ptr inner_ptr;

    CHECK_EQ(std::current_exception(), nullptr);

    try {
        throw OuterEx{10};
    } catch (OuterEx const&) {
        outer_ptr = std::current_exception();

        try {
            throw InnerEx{20};
        } catch (InnerEx const&) {
            inner_ptr = std::current_exception();
            // Inside inner catch: current_exception must be InnerEx, NOT OuterEx
            CHECK_NE(inner_ptr, outer_ptr);
        }

        // Back in outer catch: current_exception must restore to OuterEx
        std::exception_ptr restored_ptr = std::current_exception();
        CHECK_EQ(restored_ptr, outer_ptr);
    }

    // Outside all catch blocks: current_exception() must return null
    CHECK_EQ(std::current_exception(), nullptr);

    // Verify rethrowing the captured pointers restores their respective types
    bool caught_outer = false;
    try {
        std::rethrow_exception(outer_ptr);
    } catch (OuterEx const& o) { caught_outer = (o.id == 10); }
    CHECK_EQ(caught_outer, true);

    bool caught_inner = false;
    try {
        std::rethrow_exception(inner_ptr);
    } catch (InnerEx const& i) { caught_inner = (i.id == 20); }
    CHECK_EQ(caught_inner, true);
}
namespace {

// Define an arbitrary 8-byte class distinct from C++ ("GNUCC++\0" / "CLGNC++\0")
inline constexpr std::uint64_t foreign_exception_class = 0x55534552464F524EuLL;  // "USERFORN"

struct ForeignExceptionPayload {
    ::_Unwind_Exception header;
    int error_code;
    bool* cleaned_up_flag;
};

// Cleanup callback required by Itanium ABI when the exception is consumed
void foreign_cleanup(::_Unwind_Reason_Code reason, ::_Unwind_Exception* exc) noexcept {
    static_cast<void>(reason);
    auto* payload = reinterpret_cast<ForeignExceptionPayload*>(exc);
    if (payload->cleaned_up_flag) { *payload->cleaned_up_flag = true; }
}

[[noreturn]] void
raise_foreign_exception(int code, bool* cleanup_tracker, ::_Unwind_Exception* storage) {
    auto* payload                     = reinterpret_cast<ForeignExceptionPayload*>(storage);
    payload->header.exception_class   = foreign_exception_class;
    payload->header.exception_cleanup = &foreign_cleanup;
    payload->header.private_1         = 0;
    payload->header.private_2         = 0;
    payload->error_code               = code;
    payload->cleaned_up_flag          = cleanup_tracker;

    ::_Unwind_RaiseException(&payload->header);

    // If unwinding fails or finds no handler, terminate
    std::terminate();
}

struct DummyError {
    int value = 42;
};

}  // namespace

// =============================================================================
// 1. Basic Interception and Type-Filter Skipping
// =============================================================================

TEST(foreign_exceptions, typed_catch_skips_and_catch_all_intercepts) {
    alignas(ForeignExceptionPayload) char storage[sizeof(ForeignExceptionPayload)];
    bool cleaned_up       = false;
    bool caught_typed_std = false;
    bool caught_typed_int = false;
    bool caught_catch_all = false;

    try {
        try {
            raise_foreign_exception(
                101, &cleaned_up, reinterpret_cast<::_Unwind_Exception*>(storage)
            );
        } catch (std::exception const&) { caught_typed_std = true; } catch (int) {
            caught_typed_int = true;
        }
    } catch (...) { caught_catch_all = true; }

    CHECK_FALSE(caught_typed_std);
    CHECK_FALSE(caught_typed_int);
    CHECK_TRUE(caught_catch_all);
    // Cleanup callback must be invoked when exiting catch(...) block
    CHECK_TRUE(cleaned_up);
}

// =============================================================================
// 3. Foreign Exception Rethrow (throw;)
// =============================================================================

TEST(foreign_exceptions, rethrow_preserves_foreign_exception) {
    alignas(ForeignExceptionPayload) char storage[sizeof(ForeignExceptionPayload)];
    bool cleaned_up = false;
    int catch_depth = 0;

    try {
        try {
            raise_foreign_exception(
                303, &cleaned_up, reinterpret_cast<::_Unwind_Exception*>(storage)
            );
        } catch (...) {
            ++catch_depth;
            // While rethrowing, the exception is still in flight: must not be cleaned up yet
            CHECK_FALSE(cleaned_up);
            throw;  // Dispatches to _Unwind_Resume / personality rethrow
        }
    } catch (...) {
        ++catch_depth;
        CHECK_FALSE(cleaned_up);
    }

    CHECK_EQ(catch_depth, 2);
    // Only after leaving the outermost catch handler is the foreign exception consumed
    CHECK_TRUE(cleaned_up);
}

TEST(foreign_exceptions, catch_foreign_exception) {
    alignas(ForeignExceptionPayload) char storage[sizeof(ForeignExceptionPayload)];
    bool cleaned_up = false;

    bool foreign_caught = false;

    try {
        raise_foreign_exception(505, &cleaned_up, reinterpret_cast<_Unwind_Exception*>(storage));
    } catch (std::__foreign_exception const& e) {
        foreign_caught = true;
        CHECK_FALSE(cleaned_up);
        CHECK_EQ(
            e.what(), std::string_view(reinterpret_cast<char const*>(&foreign_exception_class), 8)
        );
    }

    CHECK_TRUE(cleaned_up);
    CHECK_TRUE(foreign_caught);
}

TEST(foreign_exceptions, foreign_current_ptr) {
    alignas(ForeignExceptionPayload) char storage[sizeof(ForeignExceptionPayload)];
    bool cleaned_up                 = false;
    std::exception_ptr captured_ptr = nullptr;

    try {
        raise_foreign_exception(404, &cleaned_up, reinterpret_cast<_Unwind_Exception*>(storage));
    } catch (...) { captured_ptr = std::current_exception(); }

    CHECK_TRUE(cleaned_up);
    CHECK_NE(captured_ptr, nullptr);
}

// =============================================================================
// 4. Nested Exceptions with Foreign Exception in Flight
// =============================================================================

// TEST(foreign_exceptions, throw_with_nested_handles_uncapturable_exception) {
//     alignas(ForeignExceptionPayload) char storage[sizeof(ForeignExceptionPayload)];
//     bool cleaned_up = false;
//     bool caught_outer = false;
//     bool has_nested = false;

//     try {
//         try {
//             raise_foreign_exception(404, &cleaned_up,
//             reinterpret_cast<::_Unwind_Exception*>(storage));
//         } catch (...) {
//             // Attempt to nest the foreign exception inside a standard C++ exception.
//             // Under [except.nested]: If current_exception() is null,
//             // throw_with_nested does not wrap with nested_exception or captures null.
//             std::throw_with_nested(DummyError{99});
//         }
//     } catch (const DummyError& err) {
//         caught_outer = true;
//         CHECK_EQ(err.value, 99);

//         // Inspect if a nested exception was attached
//         const auto* nested = dynamic_cast<const std::nested_exception*>(&err);
//         if (nested && nested->nested_ptr() != nullptr) {
//             has_nested = true;
//         }

//         // rethrow_if_nested must be a no-op if no valid nested exception exists
//         bool rethrown_inner = false;
//         try {
//             std::rethrow_if_nested(err);
//         } catch (...) {
//             rethrown_inner = true;
//         }
//         CHECK_FALSE(rethrown_inner);
//     } catch (...) {
//         // Should not land here
//         CHECK_TRUE(false);
//     }

//     CHECK_TRUE(caught_outer);
//     CHECK_FALSE(has_nested);
//     // The original foreign exception should be cleaned up once the catch(...) block exited
//     CHECK_TRUE(cleaned_up);
// }

namespace {

struct DummyException {};
struct InnerException {};
struct Level2Exception {};
struct Level3Exception {};

// Helper probe: records uncaught_exceptions() at destruction
struct UncaughtProbe {
    int* record_target = nullptr;
    int expected_count = -1;
    bool* ran_flag     = nullptr;

    explicit UncaughtProbe(int* target, int expected = -1, bool* ran = nullptr) noexcept
        : record_target(target), expected_count(expected), ran_flag(ran) {}

    ~UncaughtProbe() noexcept {
        int const count = std::uncaught_exceptions();
        if (record_target) { *record_target = count; }
        if (expected_count >= 0) { CHECK_EQ(count, expected_count); }
        if (ran_flag) { *ran_flag = true; }
    }
};

}  // namespace

// =============================================================================
// 1. Baseline Invariants (No Exceptions in Flight)
// =============================================================================

TEST(UncaughtExceptions, BaselineIsZero) {
    // Idle thread state
    CHECK_EQ(std::uncaught_exceptions(), 0);

    // Inside a try block before throwing
    try {
        CHECK_EQ(std::uncaught_exceptions(), 0);
    } catch (...) { CHECK_TRUE(false); }

    CHECK_EQ(std::uncaught_exceptions(), 0);
}

TEST(UncaughtExceptions, NormalDestructionObservesZero) {
    int observed_count = -1;
    bool dtor_ran      = false;

    { UncaughtProbe probe(&observed_count, 0, &dtor_ran); }

    CHECK_TRUE(dtor_ran);
    CHECK_EQ(observed_count, 0);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

// =============================================================================
// 2. Unwinding vs Handler Execution
// =============================================================================

TEST(UncaughtExceptions, ExactlyOneDuringSingleUnwind) {
    int observed_during_unwind = -1;
    bool dtor_ran              = false;
    bool catch_ran             = false;

    try {
        UncaughtProbe probe(&observed_during_unwind, 1, &dtor_ran);
        throw DummyException{};
    } catch (DummyException const&) {
        catch_ran = true;
        // As soon as the handler begins, the exception is caught
        CHECK_EQ(std::uncaught_exceptions(), 0);
    }

    CHECK_TRUE(dtor_ran);
    CHECK_TRUE(catch_ran);
    CHECK_EQ(observed_during_unwind, 1);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

TEST(UncaughtExceptions, MultipleFramesInSingleUnwindAllObserveOne) {
    int probe1_count = -1;
    int probe2_count = -1;
    int probe3_count = -1;

    try {
        UncaughtProbe p1(&probe1_count, 1);
        {
            UncaughtProbe p2(&probe2_count, 1);
            {
                UncaughtProbe p3(&probe3_count, 1);
                throw DummyException{};
            }
        }
    } catch (DummyException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_EQ(probe1_count, 1);
    CHECK_EQ(probe2_count, 1);
    CHECK_EQ(probe3_count, 1);
}

// =============================================================================
// 3. True Nested Unwinding (Count > 1)
// =============================================================================

// This is the core reason std::uncaught_exceptions() exists:
// A destructor runs during an unwind (count = 1), and inside that destructor,
// a sub-operation throws and catches its own exception. During the inner unwind,
// TWO exceptions are simultaneously active without calling std::terminate.
TEST(UncaughtExceptions, NestingReachesTwoDuringDestructorUnwind) {
    int inner_unwind_observed = -1;
    bool inner_dtor_ran       = false;
    bool outer_dtor_ran       = false;

    struct OuterDtorThrowsSubScope {
        int* inner_record;
        bool* inner_flag;
        bool* outer_flag;

        ~OuterDtorThrowsSubScope() noexcept(false) {
            // We are actively unwinding the outer exception
            CHECK_EQ(std::uncaught_exceptions(), 1);

            try {
                // Stack frame inside the destructor
                UncaughtProbe inner_probe(inner_record, 2, inner_flag);
                throw InnerException{};
            } catch (InnerException const&) {
                // Inner exception was caught; outer is still in flight
                CHECK_EQ(std::uncaught_exceptions(), 1);
            }

            // Exited inner catch; outer still in flight
            CHECK_EQ(std::uncaught_exceptions(), 1);
            *outer_flag = true;
        }
    };

    try {
        OuterDtorThrowsSubScope outer{&inner_unwind_observed, &inner_dtor_ran, &outer_dtor_ran};
        throw DummyException{};
    } catch (DummyException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_TRUE(inner_dtor_ran);
    CHECK_TRUE(outer_dtor_ran);
    CHECK_EQ(inner_unwind_observed, 2);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

TEST(UncaughtExceptions, ThreeLevelSimultaneousNesting) {
    int level3_observed = -1;

    struct Level2Dtor {
        int* target;
        ~Level2Dtor() noexcept(false) {
            CHECK_EQ(std::uncaught_exceptions(), 2);
            try {
                UncaughtProbe p(target, 3);
                throw Level3Exception{};
            } catch (Level3Exception const&) { CHECK_EQ(std::uncaught_exceptions(), 2); }
        }
    };

    struct Level1Dtor {
        int* target;
        ~Level1Dtor() noexcept(false) {
            CHECK_EQ(std::uncaught_exceptions(), 1);
            try {
                Level2Dtor l2{target};
                throw Level2Exception{};
            } catch (Level2Exception const&) { CHECK_EQ(std::uncaught_exceptions(), 1); }
        }
    };

    try {
        Level1Dtor l1{&level3_observed};
        throw DummyException{};
    } catch (DummyException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_EQ(level3_observed, 3);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

// =============================================================================
// 4. Rethrow Mechanics (throw; and std::rethrow_exception)
// =============================================================================

TEST(UncaughtExceptions, RethrowIncrementsBackToOneDuringUnwind) {
    int observed_during_rethrow = -1;

    try {
        try {
            throw DummyException{};
        } catch (DummyException const&) {
            CHECK_EQ(std::uncaught_exceptions(), 0);
            UncaughtProbe probe(&observed_during_rethrow, 1);
            throw;  // Re-enters unwinding phase
        }
    } catch (DummyException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_EQ(observed_during_rethrow, 1);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

TEST(UncaughtExceptions, RethrowExceptionIncrementsDuringUnwind) {
    std::exception_ptr ptr;
    try {
        throw DummyException{};
    } catch (...) {
        ptr = std::current_exception();
        CHECK_EQ(std::uncaught_exceptions(), 0);
    }

    CHECK_NE(ptr, nullptr);
    CHECK_EQ(std::uncaught_exceptions(), 0);

    int observed_count = -1;
    try {
        UncaughtProbe probe(&observed_count, 1);
        std::rethrow_exception(ptr);
    } catch (DummyException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_EQ(observed_count, 1);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

// =============================================================================
// 5. Throwing a New Exception From Within Catch Block
// =============================================================================

TEST(UncaughtExceptions, ThrowingDifferentExceptionFromCatchBlock) {
    // When an exception is thrown from inside a catch block, the outer exception
    // is considered already caught (handler active), so the unwinder only counts
    // the newly thrown exception as uncaught.
    int observed_count = -1;

    try {
        try {
            throw DummyException{};
        } catch (DummyException const&) {
            CHECK_EQ(std::uncaught_exceptions(), 0);
            UncaughtProbe probe(&observed_count, 1);
            throw InnerException{};  // Escapes the outer catch block
        }
    } catch (InnerException const&) { CHECK_EQ(std::uncaught_exceptions(), 0); }

    CHECK_EQ(observed_count, 1);
    CHECK_EQ(std::uncaught_exceptions(), 0);
}

struct ExA { int id{1}; };
struct ExB { int id{2}; };
struct ExC { int id{3}; };

// =============================================================================
// 1. Single Exception Lifecycle: Null -> Active -> Null
// =============================================================================

TEST(CaughtExceptions, SingleExceptionEntryActiveExit) {
    // 1. Invariant at test entry
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
    CHECK_EQ(abi::__cxa_globals.uncaught_exceptions, 0);

    bool catch_ran = false;
    abi::__cxa_exception_base* captured_head = nullptr;

    try {
        // Still null inside try prior to throw
        CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
        throw ExA{10};
    } catch (ExA& e) {
        catch_ran = true;

        // 2. Head must be populated immediately on entry to catch block
        captured_head = abi::__cxa_globals.caught_exceptions;
        CHECK_NE(captured_head, nullptr);

        // Single exception in flight: list tail must terminate with nullptr
        CHECK_EQ(captured_head->next, nullptr);

        // Handler count must be active
        CHECK_GE(captured_head->handler_count, 1u);

        // If adjusted_ptr is implemented, it points to the bound reference
        if (captured_head->adjusted_ptr != nullptr) {
            CHECK_EQ(captured_head->adjusted_ptr, static_cast<void*>(&e));
        }

        // Uncaught counter is 0 because the exception has been caught
        CHECK_EQ(abi::__cxa_globals.uncaught_exceptions, 0);
    }

    CHECK_TRUE(catch_ran);

    // 3. Invariant at exit: must be restored to nullptr by __cxa_end_catch
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
    CHECK_EQ(abi::__cxa_globals.uncaught_exceptions, 0);
}

// =============================================================================
// 2. Nested Exceptions: LIFO Push and Pop Verification
// =============================================================================

TEST(CaughtExceptions, NestedExceptionStackOrdering) {
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);

    bool outer_ran = false;
    bool inner_ran = false;

    try {
        throw ExA{100};
    } catch (ExA&) {
        outer_ran = true;
        abi::__cxa_exception_base* outer_node = abi::__cxa_globals.caught_exceptions;
        CHECK_NE(outer_node, nullptr);
        CHECK_EQ(outer_node->next, nullptr);

        try {
            // Before throwing inner exception, head is still outer_node
            CHECK_EQ(abi::__cxa_globals.caught_exceptions, outer_node);
            throw ExB{200};
        } catch (ExB&) {
            inner_ran = true;
            abi::__cxa_exception_base* inner_node = abi::__cxa_globals.caught_exceptions;

            // Inner exception pushed to the head of the singly-linked list
            CHECK_NE(inner_node, nullptr);
            CHECK_NE(inner_node, outer_node);

            // S-list structure: inner -> outer -> nullptr
            CHECK_EQ(inner_node->next, outer_node);
            CHECK_EQ(outer_node->next, nullptr);

            CHECK_GE(inner_node->handler_count, 1u);
            CHECK_GE(outer_node->handler_count, 1u);
        }

        // Exiting inner catch popped inner_node; outer_node is head again
        CHECK_EQ(abi::__cxa_globals.caught_exceptions, outer_node);
        CHECK_EQ(outer_node->next, nullptr);
    }

    CHECK_TRUE(outer_ran);
    CHECK_TRUE(inner_ran);

    // Completely clear after exiting outer catch
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
}

// =============================================================================
// 3. Three-Level Deep Nesting
// =============================================================================

TEST(CaughtExceptions, ThreeLevelDeepStackOrdering) {
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);

    try {
        throw ExA{1};
    } catch (ExA&) {
        auto* node_a = abi::__cxa_globals.caught_exceptions;
        CHECK_NE(node_a, nullptr);
        CHECK_EQ(node_a->next, nullptr);

        try {
            throw ExB{2};
        } catch (ExB&) {
            auto* node_b = abi::__cxa_globals.caught_exceptions;
            CHECK_NE(node_b, nullptr);
            CHECK_EQ(node_b->next, node_a);

            try {
                throw ExC{3};
            } catch (ExC&) {
                auto* node_c = abi::__cxa_globals.caught_exceptions;
                CHECK_NE(node_c, nullptr);

                // List order: C -> B -> A -> nullptr
                CHECK_EQ(node_c->next, node_b);
                CHECK_EQ(node_b->next, node_a);
                CHECK_EQ(node_a->next, nullptr);
            }

            // Exited C: B -> A -> nullptr
            CHECK_EQ(abi::__cxa_globals.caught_exceptions, node_b);
            CHECK_EQ(node_b->next, node_a);
        }

        // Exited B: A -> nullptr
        CHECK_EQ(abi::__cxa_globals.caught_exceptions, node_a);
        CHECK_EQ(node_a->next, nullptr);
    }

    // Exited A: nullptr
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
}

// =============================================================================
// 4. Rethrow (`throw;`): Node Identity & Handler Count Invariant
// =============================================================================

TEST(CaughtExceptions, RethrowMaintainsNodeIdentity) {
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);

    abi::__cxa_exception_base* inner_recorded_node = nullptr;
    bool caught_rethrow = false;

    try {
        try {
            throw ExA{42};
        } catch (ExA&) {
            inner_recorded_node = abi::__cxa_globals.caught_exceptions;
            CHECK_NE(inner_recorded_node, nullptr);

            // Re-throw: node must be kept alive across the unwind transition
            throw;
        }
    } catch (ExA&) {
        caught_rethrow = true;
        abi::__cxa_exception_base* outer_node = abi::__cxa_globals.caught_exceptions;

        // Rethrow must refer to the exact same abi::__cxa_exception_base instance
        CHECK_EQ(outer_node, inner_recorded_node);
        CHECK_EQ(outer_node->next, nullptr);
        CHECK_GE(outer_node->handler_count, 1u);
    }

    CHECK_TRUE(caught_rethrow);
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
}

// =============================================================================
// 5. Unwinding Escaping a Catch Block (Pop via Cleanup Landing Pad)
// =============================================================================

TEST(CaughtExceptions, ThrowingOutOfCatchPopsCaughtNode) {
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);

    abi::__cxa_exception_base* node_a = nullptr;
    bool outer_caught_b = false;

    try {
        try {
            throw ExA{1};
        } catch (ExA&) {
            node_a = abi::__cxa_globals.caught_exceptions;
            CHECK_NE(node_a, nullptr);

            // Throwing ExB escapes ExA's catch block.
            // Phase 2 unwinding MUST run the cleanup for this catch block,
            // calling __cxa_end_catch and popping node_a from caught_exceptions.
            throw ExB{2};
        }
    } catch (ExB&) {
        outer_caught_b = true;
        auto* node_b = abi::__cxa_globals.caught_exceptions;

        CHECK_NE(node_b, nullptr);
        CHECK_NE(node_b, node_a);

        // node_a must have been popped and destroyed; node_b is the sole node
        CHECK_EQ(node_b->next, nullptr);
    }

    CHECK_TRUE(outer_caught_b);
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
}

// =============================================================================
// 6. exception_ptr Capture: Reference Count vs Caught List Invariant
// =============================================================================

TEST(CaughtExceptions, ExceptionPtrPoppedFromListOnCatchExit) {
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
    std::exception_ptr ptr;

    try {
        throw ExA{999};
    } catch (...) {
        ptr = std::current_exception();
        CHECK_NE(abi::__cxa_globals.caught_exceptions, nullptr);
    }

    // Even though 'ptr' keeps the exception payload and header alive in memory,
    // __cxa_end_catch must have unlinked it from caught_exceptions!
    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);

    // Re-entering via rethrow_exception links it back into caught_exceptions
    try {
        std::rethrow_exception(ptr);
    } catch (ExA&) {
        CHECK_NE(abi::__cxa_globals.caught_exceptions, nullptr);
        CHECK_EQ(abi::__cxa_globals.caught_exceptions->next, nullptr);
    }

    CHECK_EQ(abi::__cxa_globals.caught_exceptions, nullptr);
}

TEST_MAIN()


// TODO see below
/*
Test Cases to Run Through This Harness

    Basic RAII + noexcept pass-through:

        outer() sets target_cfa (using __builtin_dwarf_cfa() or a helper frame), calls middle() noexcept, which calls inner(), which allocates a _Unwind_Exception (with exception_class = 0x5445535400000000ULL and a cleanup callback that sets bool deleted = true) and calls _Unwind_ForcedUnwind(exc, stop_fn, &target).

        Verify: Destructors in inner() and middle() ran, noexcept on middle() did not call std::terminate(), stop_fn deleted exc, and longjmp landed cleanly back in outer().

    catch (...) without throw; (auto-resume check):

        Put try { inner(); } catch (...) { caught = true; } (no throw;) in middle().

        Verify: caught == true, __cxa_end_catch() automatically called _Unwind_Resume(exc), and unwinding still reached outer().

    catch (std::__forced_unwind&) with explicit throw;:

        Put try { inner(); } catch (std::__forced_unwind&) { caught_forced = true; throw; } in middle().

        Verify: caught_forced == true and unwinding resumed cleanly.

    Escaping throw 42; inside catch (...) (must std::terminate()):

        Override std::set_terminate to set a flag / longjmp out, then run try { inner(); } catch (...) { throw 42; }.

        Verify: Your saved_count check in __cxa_end_catch() fired std::terminate().

    Nested local try { throw 1; } catch (int) {} inside catch (...):

        Put a locally caught throw 1 inside catch (...) during forced unwind.

        Verify: Does not terminate, and still resumes the forced unwind when leaving the outer catch (...).

    End-of-stack (_UA_END_OF_STACK) test:

        Pass target_cfa = UINTPTR_MAX so stop_fn never matches any frame.

        Verify: unwind_phase<3> reaches RIP == 0, zeros RSP, calls stop_fn one final time with _UA_END_OF_STACK set, and aborts cleanly instead of segfaulting.*/