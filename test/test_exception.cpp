#include "tests.hpp"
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

TEST_MAIN()
