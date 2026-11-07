#include <__config.hpp>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cxxabi.h>
#include <exception>
#include <string_view>

namespace std {

exception::~exception()         = default;
bad_exception::~bad_exception() = default;

// TODO we print uncaught, but terminate may result due to a problem in the unwinder
[[noreturn]] static void __default_terminate() {
    __debug_print("std::terminate() called");
#if _STD_HAS_EH
#  if defined(__arm__)
    auto* exc = abi::__cxa_globals.caught_exceptions;
    if (exc) {
        bool native = std::string_view(exc->ucb.exception_class, 8) == string_view("FREEC++", 8);
        if (native) {
            __debug_print(": uncaught exception of type ");
            __debug_print(exc->exceptionType->name());

            // If derived from std::exception, print what();
            auto const* catch_type = &typeid(std::exception);
            void* ptr              = exc->exception;
            if (catch_type->__can_catch(exc->exceptionType, false, ptr)) {
                // ptr is updated
                __debug_print(": ");
                __debug_print(static_cast<std::exception const*>(ptr)->what());
            }

        } else {
            __debug_print(": uncaught foreign exception");
        }
    }
#  else
    auto* exc = abi::__cxa_globals.caught_exceptions;
    if (exc) {
        constexpr char id[] = "FREEC++";
        bool native = exc->exception_class == std::bit_cast<uint64_t>(id);
        if (native) {
            abi::__cxa_exception* cxa;
            if (exc->is_dependent) cxa = static_cast<abi::__cxa_dependent_exception*>(exc)->original;
            else cxa = static_cast<abi::__cxa_exception*>(exc);

            __debug_print(": uncaught exception of type ");
            __debug_print(cxa->exception_type->name());

            // If derived from std::exception, print what();
            auto const* catch_type = &typeid(std::exception);
            void* ptr              = cxa->stored_exception;
            if (catch_type->__can_catch(cxa->exception_type, false, ptr)) {
                // ptr is updated
                __debug_print(": ");
                __debug_print(static_cast<std::exception const*>(ptr)->what());
            }

        } else {
            __debug_print(": uncaught foreign exception");
        }
    }
#  endif
#endif

    __debug_print("\n");
    std::abort();
}

// TODO Should we pass a message?
constinit static std::atomic<terminate_handler> handler_ = __default_terminate;

void __terminate(terminate_handler h) noexcept {
    _TRY {
        if (h)
            h();
        else
            std::abort();
    }
    _CATCHALL {
        std::abort();
    }
    std::abort();
}

void terminate() noexcept {
    __terminate(handler_.load(memory_order::acquire));
}

terminate_handler get_terminate() noexcept {
    return handler_.load(memory_order::acquire);
}

terminate_handler set_terminate(terminate_handler h) noexcept {
    return handler_.exchange(h, memory_order::acq_rel);
}

}  // namespace std
