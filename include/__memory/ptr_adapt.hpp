#pragma once

#include <__memory/base.hpp>
#include <__memory/shared_ptr.h>
#include <experimental/scope>
#include <new>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <__config.hpp>

namespace std {

namespace __detail {

// Determines POINTER_OF_OR(Smart, Pointer) [memory.general]
template<class Smart, class Fallback> struct __pointer_of_or {
    using type = Fallback;
};

template<class Smart, class Fallback> requires requires { typename Smart::pointer; }
struct __pointer_of_or<Smart, Fallback> {
    using type = typename Smart::pointer;
};

template<class Smart, class Fallback> requires(!requires { typename Smart::pointer; }) && requires {
    typename Smart::element_type;
} struct __pointer_of_or<Smart, Fallback> {
    using type = typename Smart::element_type*;
};

template<class Smart, class Fallback>
using __pointer_of_or_t = typename __pointer_of_or<Smart, Fallback>::type;

// Determines POINTER_OF(Smart) [memory.general]
template<class Smart> struct __pointer_of {
    using type = void*;
};

template<class Smart> requires requires { typename Smart::pointer; } struct __pointer_of<Smart> {
    using type = typename Smart::pointer;
};

template<class Smart> requires(!requires { typename Smart::pointer; }) && requires {
    typename Smart::element_type;
} struct __pointer_of<Smart> {
    using type = typename Smart::element_type*;
};

template<class Smart> using __pointer_of_t = typename __pointer_of<Smart>::type;

}  // namespace __detail

// [out.ptr.t], class template out_ptr_t
template<class Smart, class Pointer, class... Args> class out_ptr_t {
    Smart& s;
    tuple<Args...> a;

    mutable union {
        Pointer ptr;
        void* vptr;
    } store;

public:
    constexpr explicit out_ptr_t(Smart& smart, Args... args): s(smart), a(FWD(args)...) {
        ::new (std::addressof(store.ptr)) Pointer();
        if constexpr (requires { s.reset(); }) {
            s.reset();
        } else if constexpr (is_constructible_v<Smart>) {
            s = Smart();
        } else {
            static_assert(
                sizeof(Smart) == 0,
                "Smart must be resettable via .reset() or default-constructible."
            );
        }
    }

    out_ptr_t(out_ptr_t const&)            = delete;
    out_ptr_t& operator=(out_ptr_t const&) = delete;

    constexpr ~out_ptr_t() {
        using SP  = __detail::__pointer_of_or_t<Smart, Pointer>;
        Pointer p = nullptr;

        if constexpr (is_pointer_v<Pointer>) {
            if consteval {
                if (std::is_within_lifetime(&store.vptr))
                    p = static_cast<Pointer>(store.vptr);
                else
                    p = store.ptr;
            } else {
                p = std::bit_cast<Pointer>(store);
            }
        } else {
            p = store.ptr;
        }

        if (p) {
            if constexpr (requires(Pointer p) {
                              std::apply(
                                  [&](auto&&... args) {
                                      s.reset(static_cast<SP>(p), FWD(args)...);
                                  },
                                  std::move(a)
                              );
                          }) {
                std::apply(
                    [&](auto&&... args) { s.reset(static_cast<SP>(p), FWD(args)...); }, std::move(a)
                );
            } else if constexpr (is_constructible_v<Smart, SP, Args...>) {
                std::apply(
                    [&](auto&&... args) { s = Smart(static_cast<SP>(p), FWD(args)...); },
                    std::move(a)
                );
            } else {
                static_assert(
                    sizeof(Smart) == 0, "Smart cannot be reset or constructed with (SP, Args...)."
                );
            }
        }
    }

    constexpr operator Pointer*() const noexcept { return std::addressof(store.ptr); }

    constexpr operator void**() const noexcept requires(!is_same_v<Pointer, void*>) {
        static_assert(
            is_pointer_v<Pointer>, "Pointer must be a raw pointer type to convert to void**."
        );
        store.vptr = store.ptr;  // Trivial types
        return std::addressof(store.vptr);
    }
};

template<class Pointer, class Del, class Alloc>
struct __sp_out_ptr_control: __shared_ptr_control_base {
    using SelfAtr   = allocator_traits<Alloc>::template rebind_alloc<__sp_out_ptr_control>;
    using SelfAlloc = SelfAtr::allocator_type;

    constexpr void __on_zero_shared() noexcept override { del(ptr); }

    static constexpr void
    operator delete(__sp_out_ptr_control* self, destroying_delete_t) noexcept {
        auto alloc = self->alloc;
        SelfAtr::destroy(alloc, self);
        SelfAtr::deallocate(alloc, pointer_traits<typename SelfAtr::pointer>::pointer_to(self), 1);
    }

    constexpr void* __try_get_deleter(type_info const& id) noexcept override {
#if _STD_HAS_RTTI
        if (id == typeid(Del)) return std::addressof(del);
#endif
        return nullptr;
    }

    constexpr __sp_out_ptr_control(Del d, auto alloc)
        : ptr(nullptr), del(std::move(d)), alloc(std::move(alloc)) {}

    Pointer ptr;
    [[no_unique_address]] Del del;
    [[no_unique_address]] SelfAlloc alloc;
};

template<class T, class Pointer, class... As> class out_ptr_t<shared_ptr<T>, Pointer, As...> {
    shared_ptr<T>& sp;
    tuple<As...> as;

    union {
        Pointer ptr;
        void* vptr;
    } store;

    static_assert(sizeof...(As) == 1 || sizeof...(As) == 2);

    using Alloc = decltype([] {
        if constexpr (sizeof...(As) == 2)
            return type_identity<
                typename allocator_traits<As...[1]>::template rebind_alloc<void>>();
        else
            return type_identity<allocator<void>>();
    }())::type;
    static constexpr Alloc get_alloc(As&&... as) {
        if constexpr (sizeof...(As) == 2)
            return as...[1];
        else
            return Alloc();
    }

    using Ctrl   = __sp_out_ptr_control<Pointer, As...[0], Alloc>;
    using CAtr   = allocator_traits<Alloc>::template rebind_traits<Ctrl>;
    using CAlloc = CAtr::allocator_type;

    Ctrl* control = nullptr;

public:
    constexpr out_ptr_t(shared_ptr<T>& sp, As... as): sp(sp), as(FWD(as)...) {
        ::new (std::addressof(store.ptr)) Pointer(nullptr);

        CAlloc alloc = get_alloc(FWD(as)...);
        auto ptr     = CAtr::allocate(alloc, 1);
        experimental::scope_fail _([&] { CAtr::deallocate(alloc, ptr, 1); });

        CAtr::construct(alloc, std::to_address(ptr), FWD(as...[0]), Alloc(alloc));

        control = std::to_address(ptr);
        sp.reset();
    }

    constexpr ~out_ptr_t() {
        Pointer p;
        if constexpr (is_pointer_v<Pointer>) {
            if consteval {
                if (is_within_lifetime(&store.vptr))
                    p = static_cast<Pointer>(store.vptr);
                else
                    p = store.ptr;
            } else {
                p = std::bit_cast<Pointer>(store);
            }
        } else {
            p = store.ptr;
        }

        auto p2      = static_cast<shared_ptr<T>::element_type*>(p);
        control->ptr = p2;
        sp           = shared_ptr<T>(p2, control);
        // sp now owns the control and will delete it.
    }

    constexpr operator Pointer*() const noexcept { return std::addressof(store.ptr); }

    constexpr operator void**() const noexcept requires(!is_same_v<Pointer, void*>) {
        static_assert(
            is_pointer_v<Pointer>, "Pointer must be a raw pointer type to convert to void**."
        );
        store.vptr = store.ptr;  // Trivial types
        return std::addressof(store.vptr);
    }
};

// [out.ptr], function template out_ptr
template<class Pointer = void, class Smart, class... Args>
constexpr auto out_ptr(Smart& s, Args&&... args) {
    using P = conditional_t<is_void_v<Pointer>, __detail::__pointer_of_t<Smart>, Pointer>;
    return out_ptr_t<Smart, P, Args&&...>(s, FWD(args)...);
}

// [inout.ptr.t], class template inout_ptr_t
template<class Smart, class Pointer, class... Args> class inout_ptr_t {
    Smart& s;
    tuple<Args...> a;

    mutable union {
        Pointer ptr;
        void* vptr;
    } store;

public:
    constexpr explicit inout_ptr_t(Smart& smart, Args... args): s(smart), a(FWD(args)...) {
        ::new (std::addressof(store.ptr)) Pointer([&]() -> Pointer {
            if constexpr (is_pointer_v<Smart>) {
                return smart;
            } else {
                return smart.get();
            }
        }());
    }

    inout_ptr_t(inout_ptr_t const&)            = delete;
    inout_ptr_t& operator=(inout_ptr_t const&) = delete;

    constexpr ~inout_ptr_t() {
        using SP = __detail::__pointer_of_or_t<Smart, Pointer>;

        Pointer p = nullptr;
        if constexpr (is_pointer_v<Pointer>) {
            if consteval {
                if (is_within_lifetime(&store.vptr))
                    p = static_cast<Pointer>(store.vptr);
                else
                    p = store.ptr;
            } else {
                p = std::bit_cast<Pointer>(store);
            }
        } else {
            p = store.ptr;
        }

        if constexpr (is_pointer_v<Smart>) {
            // (11.1) Raw pointers are updated unconditionally
            std::apply(
                [&](auto&&... args) { s = Smart(static_cast<SP>(p), FWD(args)...); }, std::move(a)
            );
        } else {
            // (11.2 & 11.3) Release original ownership from the smart pointer
            if constexpr (requires { s.release(); }) { s.release(); }

            // If the C function produced a valid new pointer, reset/construct Smart
            if (p) {
                if constexpr (requires(Pointer p) {
                                  std::apply(
                                      [&](auto&&... args) {
                                          s.reset(static_cast<SP>(p), FWD(args)...);
                                      },
                                      std::move(a)
                                  );
                              }) {
                    std::apply(
                        [&](auto&&... args) { s.reset(static_cast<SP>(p), FWD(args)...); },
                        std::move(a)
                    );
                } else if constexpr (is_constructible_v<Smart, SP, Args...>) {
                    std::apply(
                        [&](auto&&... args) { s = Smart(static_cast<SP>(p), FWD(args)...); },
                        std::move(a)
                    );
                } else {
                    static_assert(
                        sizeof(Smart) == 0,
                        "Smart cannot be reset or constructed with (SP, Args...)."
                    );
                }
            }
        }
    }

    constexpr operator Pointer*() const noexcept { return std::addressof(store.ptr); }

    constexpr operator void**() const noexcept requires(!is_same_v<Pointer, void*>) {
        static_assert(
            is_pointer_v<Pointer>, "Pointer must be a raw pointer type to convert to void**."
        );
        store.vptr = store.ptr;  // Trivial
        return &store.vptr;
    }
};

// [inout.ptr], function template inout_ptr
template<class Pointer = void, class Smart, class... Args>
constexpr auto inout_ptr(Smart& s, Args&&... args) {
    using P = conditional_t<is_void_v<Pointer>, __detail::__pointer_of_t<Smart>, Pointer>;
    return inout_ptr_t<Smart, P, Args&&...>(s, FWD(args)...);
}

}  // namespace std
