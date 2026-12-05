#include "__memory/base.hpp"
#include "eh.hpp"
#include "emergency_allocate.hpp"
#include "leb128.hpp"

#include <atomic>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cxxabi.h>
#include <exception>
#include <new>
#include <string_view>
#include <typeinfo>
#include <unwind.h>
#include <utility>

using std::byte;

namespace __cxxabiv1 {

static constexpr char __our_class[8] = "FREEC++";
static constexpr uint64_t our_class  = std::bit_cast<uint64_t>(__our_class);

__cxa_exception_base* cxa_from_unwind(_Unwind_Exception* ex) noexcept {
    return static_cast<__cxa_exception_base*>(ex);
}

static __cxa_exception* chase_cxa_from_base(__cxa_exception_base* base) noexcept {
    if (base->is_dependent)
        return static_cast<__cxa_dependent_exception*>(base)->original;
    else
        return static_cast<__cxa_exception*>(base);
}

struct call_site_match {
    uintptr_t landing_pad   = 0;
    uintptr_t action_offset = 0;
    byte const* action_base = nullptr;
    byte const* ttable_base = nullptr;
    byte ttable_enc         = DW_EH_PE::omit;
};

static size_t ttable_entry_size(byte enc) noexcept {
    switch (uint8_t(enc) & 0x07) {
    case 0x02: return 2;  // udata2 / sdata2
    case 0x03: return 4;  // udata4 / sdata4
    case 0x04: return 8;  // udata8 / sdata8
    default: return sizeof(void*);
    }
}

static _Unwind_Reason_Code install_context(
    _Unwind_Context* context, _Unwind_Exception* exceptionObject, uintptr_t landing_pad,
    uintptr_t switch_value
) noexcept {
    _Unwind_SetGR(
        context, __builtin_eh_return_data_regno(0), reinterpret_cast<uintptr_t>(exceptionObject)
    );
    _Unwind_SetGR(context, __builtin_eh_return_data_regno(1), switch_value);
    _Unwind_SetIP(context, landing_pad);
    return _URC_INSTALL_CONTEXT;
}

static std::type_info const*
read_type_descriptor(byte const* ttable_base, byte ttable_enc, int64_t type_filter) noexcept {
    byte const* ptr = ttable_base - (type_filter * ttable_entry_size(ttable_enc));
    auto base       = reinterpret_cast<uintptr_t>(ptr);
    auto raw_ptr    = *read_encoded_pointer(ptr, ttable_enc, base);
    return reinterpret_cast<std::type_info const*>(raw_ptr);
}

static bool parse_lsda_and_match(_Unwind_Context* context, call_site_match& out) noexcept {
    auto const* lsda = reinterpret_cast<byte const*>(_Unwind_GetLanguageSpecificData(context));
    if (lsda == nullptr) { return false; }

    uintptr_t const ip           = _Unwind_GetIP(context);
    uintptr_t const region_start = _Unwind_GetRegionStart(context);

    // --- Parse LSDA Header ---
    auto lsda_cur = lsda;
    auto lp_enc   = *lsda_cur++;
    auto lp_start = read_encoded_pointer(lsda_cur, lp_enc, region_start).value_or(region_start);

    out.ttable_enc  = *lsda_cur++;
    out.ttable_base = nullptr;
    if (out.ttable_enc != DW_EH_PE::omit) {
        auto ttable_off = read_uleb128(lsda_cur);
        out.ttable_base = lsda_cur + ttable_off;
    }

    auto callsite_enc        = *lsda_cur++;
    auto callsite_len        = read_uleb128(lsda_cur);
    auto const* callsite_end = lsda_cur + callsite_len;
    out.action_base          = callsite_end;

    // --- Match Call Site ---
    auto const ip_offset = ip - 1 - lp_start;

    while (lsda_cur < callsite_end) {
        auto start  = *read_encoded_pointer(lsda_cur, callsite_enc);
        auto len    = *read_encoded_pointer(lsda_cur, callsite_enc);
        auto lp     = *read_encoded_pointer(lsda_cur, callsite_enc);
        auto action = read_uleb128(lsda_cur);

        if (ip_offset >= start && ip_offset < start + len) {
            out.landing_pad   = lp == 0 ? 0 : lp + lp_start;
            out.action_offset = action;
            return true;
        }
    }

    return false;
}

extern "C" _Unwind_Reason_Code __gxx_personality_v0(
    int version, _Unwind_Action actions, uint64_t exceptionClass,
    struct _Unwind_Exception* exceptionObject, struct _Unwind_Context* context
) noexcept {
    auto const fatal =
        (actions & _UA_SEARCH_PHASE) ? _URC_FATAL_PHASE1_ERROR : _URC_FATAL_PHASE2_ERROR;
    if (version != 1) return fatal;

    bool const is_native = (exceptionClass == our_class);
    bool const is_forced = actions & _UA_FORCE_UNWIND;
    if (is_forced) assert(!(actions & _UA_SEARCH_PHASE));

    // Fast-path: Phase 2 landing on the designated handler frame (native cached)
    if ((actions & _UA_HANDLER_FRAME) && is_native) {
        __cxa_exception_base* exc = cxa_from_unwind(exceptionObject);
        return install_context(context, exceptionObject, exc->landing_pad, exc->handler_value);
    }

    call_site_match match;
    if (!parse_lsda_and_match(context, match) || match.landing_pad == 0) {
        return _URC_CONTINUE_UNWIND;
    }

    // Call site with cleanup only (no action records)
    if (match.action_offset == 0) {
        if (actions & _UA_SEARCH_PHASE) return _URC_CONTINUE_UNWIND;
        return install_context(context, exceptionObject, match.landing_pad, 0);
    }

    // --- Walk Action Table ---
    byte const* cur_action = match.action_base + match.action_offset - 1;

    while (true) {
        auto type_filter = read_sleb128(cur_action);
        auto save        = cur_action;
        auto next_action = read_sleb128(cur_action);

        // 1. Cleanup record
        if (type_filter == 0) {
            if ((actions & _UA_CLEANUP_PHASE) && !(actions & _UA_HANDLER_FRAME)) {
                return install_context(context, exceptionObject, match.landing_pad, 0);
            }
        }
        // 2. Exception specification (noexcept / throw(...))
        else if (type_filter < 0) {
            if (!is_forced) return fatal;
        }
        // 3. Catch clause
        else {
            auto const* tp = read_type_descriptor(match.ttable_base, match.ttable_enc, type_filter);

            if (is_forced) {
                if (tp == nullptr || *tp == typeid(std::__forced_unwind)) {
                    return install_context(
                        context, exceptionObject, match.landing_pad, type_filter
                    );
                }
            }

            // Foreign exceptions: only match catch (...) and catch (__foreign_exception)
            else if (!is_native) {
                if (tp == nullptr || *tp == typeid(std::__foreign_exception)) {
                    if (actions & _UA_SEARCH_PHASE) return _URC_HANDLER_FOUND;
                    if (actions & _UA_HANDLER_FRAME)
                        return install_context(
                            context, exceptionObject, match.landing_pad, type_filter
                        );
                }
            }

            // Native exceptions: check catch (...) or RTTI match
            else if (is_native && (actions & _UA_SEARCH_PHASE)) {
                __cxa_exception_base* cxa = cxa_from_unwind(exceptionObject);
                __cxa_exception* orig     = chase_cxa_from_base(cxa);
                void* cppobj              = orig->stored_exception;

                if (tp == nullptr || tp->__can_catch(orig->exception_type, false, cppobj)) {
                    cxa->landing_pad   = match.landing_pad;
                    cxa->adjusted_ptr  = cppobj;
                    cxa->handler_value = type_filter;
                    return _URC_HANDLER_FOUND;
                }
            }
        }

        if (next_action == 0) break;
        cur_action = save + next_action;
    }

    return _URC_CONTINUE_UNWIND;
}

// Gets the __cxa_exception from its stored object
static __cxa_exception* cxa_from_except_ptr(void* ex) noexcept {
    assert(ex != nullptr);
#pragma clang diagnostic ignored "-Winvalid-offsetof"
    return reinterpret_cast<__cxa_exception*>(
        reinterpret_cast<uintptr_t>(ex) - offsetof(__cxa_exception, stored_exception)
    );
}

void* __cxa_allocate_exception(size_t n) {
    auto size            = n + sizeof(__cxa_exception);
    __cxa_exception* exc = (__cxa_exception*)::operator new(size, std::nothrow);
    if (!exc) exc = (__cxa_exception*)std::__emergency_allocate(size);
    if (!exc) std::terminate();
    exc = std::construct_at(exc);

    exc->next          = nullptr;
    exc->handler_count = 0;
    exc->refcount      = 0;
    exc->rethrow       = false;
    exc->is_dependent  = false;
    // exc->is_forced     = false;

    return exc->stored_exception;
}

void __cxa_free_exception(void* thrown) noexcept {
    auto base = cxa_from_except_ptr(thrown);
    if (std::__is_emergency_ptr(base))
        std::__emergency_free(base);
    else
        ::operator delete(base);
}

static void destroy_wrapper(_Unwind_Reason_Code, _Unwind_Exception* ex) noexcept {
    auto cxa = cxa_from_unwind(ex);
    __cxa_decrement_exception_refcount(cxa);
}

[[noreturn]] static void call_terminate(__cxa_exception_base* ex) {
    if (ex) { __cxa_begin_catch(static_cast<_Unwind_Exception*>(ex)); }
    std::terminate();
}

void __cxa_throw(void* thrown, std::type_info const* tinfo, void (*dest)(void*)) {
    __cxa_exception* exc   = cxa_from_except_ptr(thrown);
    exc->exception_class   = our_class;
    exc->exception_cleanup = &destroy_wrapper;

    exc->exception_type = tinfo;
    exc->dtor           = dest;
    exc->refcount       = 1;

    __cxa_globals.uncaught_exceptions += 1;

    _Unwind_RaiseException(exc);
    call_terminate(exc);
}

void* __cxa_get_exception_ptr(void* unwind_) noexcept {
    _Unwind_Exception* ue = static_cast<_Unwind_Exception*>(unwind_);
    if (ue->exception_class == our_class) {
        auto cxa = chase_cxa_from_base(cxa_from_unwind(ue));
        return cxa->stored_exception;
    } else {
        return std::__start_lifetime_as<std::__foreign_exception>(ue);
    }
}

void* __cxa_begin_catch(void* unwind_) noexcept {
    _Unwind_Exception* ue = static_cast<_Unwind_Exception*>(unwind_);
    __cxa_exception_base* cxa;

    if (ue->exception_class == our_class) {
        cxa                                = cxa_from_unwind(ue);
        __cxa_globals.uncaught_exceptions -= 1;

    } else {
        // Foreign exception
        // Allocate a dummy marker, and put the unwind_header into private_1 of the dummy.
        // The dummy's unwind_header is never used
        // This dummy lives until cxa_end_catch
        if (__cxa_globals.caught_exceptions
            && __cxa_globals.caught_exceptions->private_1 == reinterpret_cast<uintptr_t>(ue)) {
            cxa = __cxa_globals.caught_exceptions;
        } else {
            void* ex            = __cxa_allocate_exception(0);
            auto nw             = chase_cxa_from_base(cxa_from_except_ptr(ex));
            cxa                 = nw;
            nw->exception_type  = nullptr;
            nw->exception_class = ue->exception_class;
            nw->private_1       = reinterpret_cast<uintptr_t>(ue);
            nw->refcount        = 1;
            nw->handler_count   = 0;
            // nw->is_forced       = __Unwind_Is_Forced(ue);
            cxa->saved_count = __cxa_globals.uncaught_exceptions;
        }
    }

    cxa->handler_count += 1;
    if (__cxa_globals.caught_exceptions != cxa) {
        cxa->next = std::exchange(__cxa_globals.caught_exceptions, cxa);
    }
    cxa->rethrow = false;

    return __cxa_get_exception_ptr(unwind_);
}

void __cxa_end_catch() noexcept {
    auto cxa            = __cxa_globals.caught_exceptions;
    cxa->handler_count -= 1;

    if (cxa->handler_count == 0 && !cxa->rethrow) {
        __cxa_globals.caught_exceptions = cxa->next;
        cxa->next                       = nullptr;

        if (cxa->exception_class == our_class) {
            __cxa_decrement_exception_refcount(cxa);
        } else {
            assert(!cxa->is_dependent);  // Foreign cannot be in std::rethrow_exception, it captures
            // by make_exception_ptr which creates a new c++ exception
            auto* ue         = reinterpret_cast<_Unwind_Exception*>(cxa->private_1);
            auto saved_count = cxa->saved_count;
            bool const reth  = cxa->rethrow;
            __cxa_free_exception(static_cast<__cxa_exception*>(cxa)->stored_exception);

            if (__Unwind_Is_Forced(ue)) {
                if (__cxa_globals.uncaught_exceptions != saved_count) std::terminate();
                if (!reth) _Unwind_Resume(ue);
            } else {
                _Unwind_DeleteException(ue);
            }
        }
    }
}

void __cxa_rethrow() {
    auto cxa = __cxa_globals.caught_exceptions;
    if (!cxa) std::terminate();

    cxa->rethrow = true;

    if (cxa->exception_class == our_class) {
        __cxa_globals.uncaught_exceptions += 1;
        _Unwind_RaiseException(cxa);
    } else {
        auto* ue = reinterpret_cast<_Unwind_Exception*>(cxa->private_1);
        if (__Unwind_Is_Forced(ue))
            _Unwind_Resume(ue);
        else
            _Unwind_RaiseException(ue);
    }
    call_terminate(cxa);
}

void __cxa_increment_exception_refcount(__cxa_exception_base* exc) noexcept {
    assert(exc->exception_class == our_class);
    std::atomic_ref ref(chase_cxa_from_base(exc)->refcount);
    ref.store_add(1, std::memory_order::relaxed);
}

void __cxa_decrement_exception_refcount(__cxa_exception_base* base) noexcept {
    if (!base) return;

    if (base->is_dependent) {
        auto* dep     = static_cast<__cxa_dependent_exception*>(base);
        auto* primary = dep->original;

        // 1. Unconditionally deallocate the dependent wrapper
        ::operator delete(dep);

        // 2. Decrement the shared refcount on the primary
        std::atomic_ref ref(primary->refcount);
        if (ref.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            if (primary->dtor) { primary->dtor(primary->stored_exception); }
            __cxa_free_exception(primary->stored_exception);
        }
    } else {
        // Direct primary exception
        auto* primary = static_cast<__cxa_exception*>(base);
        std::atomic_ref ref(primary->refcount);
        if (ref.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            if (primary->dtor) { primary->dtor(primary->stored_exception); }
            __cxa_free_exception(primary->stored_exception);
        }
    }
}

}  // namespace __cxxabiv1

std::exception_ptr std::current_exception() noexcept {
    auto top = abi::__cxa_globals.caught_exceptions;
    if (!top) return nullptr;

    if (top->exception_class == abi::our_class) {
        auto cxa = abi::chase_cxa_from_base(top);
        abi::__cxa_increment_exception_refcount(cxa);
        return exception_ptr(cxa);
    } else if (__Unwind_Is_Forced(top)) {
        __forced_unwind fu;
        fu.exception_class = top->exception_class;
        return make_exception_ptr(fu);
    } else {
        __foreign_exception fe;
        fe.exception_class = top->exception_class;
        return make_exception_ptr(fe);
    }
}

void std::rethrow_exception(exception_ptr p) {
    assert(p != nullptr);

    abi::__cxa_dependent_exception* exc = new (std::nothrow) abi::__cxa_dependent_exception{};
    auto orig                           = p.__get();
    if (!exc) std::terminate();

    exc->exception_class   = abi::our_class;
    exc->exception_cleanup = orig->exception_cleanup;
    exc->handler_count     = 0;
    exc->is_dependent      = true;
    exc->rethrow           = false;
    exc->original          = orig;
    abi::__cxa_increment_exception_refcount(orig);

    abi::__cxa_globals.uncaught_exceptions += 1;

    _Unwind_RaiseException(exc);
    abi::call_terminate(exc);
}

std::string_view std::__foreign_exception::what() const noexcept {
    return string_view(reinterpret_cast<char const*>(&exception_class), 8);
}

std::string_view std::__forced_unwind::what() const noexcept {
    return string_view(reinterpret_cast<char const*>(&exception_class), 8);
}
