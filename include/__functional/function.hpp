#pragma once

#include <__functional/core.hpp>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace std {
class bad_function_call: public exception {
public:
    // see [exception] for the specification of the special member functions
    char const* what() const noexcept override { return "bad_function_call"; }
};

template<class> class function;

enum class __func_opcode_t {
    dtor,
    copy,
    move,  // Also destroys
    type,
    value,
};

template<class R, class... As> class function<R(As...)> {
public:
    using result_type = R;

    // [func.wrap.func.con], construct/copy/destroy
    constexpr function() noexcept = default;

    constexpr function(nullptr_t) noexcept: function() {}

    function(function const& o): cache(o.cache), manager(o.manager) {
        manager(__func_opcode_t::copy, buffer, o.buffer);
    }

    function(function&& f) noexcept
        : cache(std::exchange(f.cache, &default_cache)),
          manager(std::exchange(f.manager, &default_manager)) {
        manager(__func_opcode_t::move, buffer, f.buffer);
        // other is destroyed by manager afetr move
    }

    template<class F, class FD = decay_t<F>>
    requires(!is_same_v<FD, function>) && is_invocable_r_v<R, FD&, As...> function(F&& f) {
        static_assert(
            is_copy_constructible_v<FD> && is_constructible_v<FD, F>, "Stored type must be copyable"
        );

        if constexpr (is_pointer_v<FD> || is_member_pointer_v<FD>) {
            if (f == nullptr) return;
        }
        if constexpr (__is_specialization_of_v<function, remove_cvref_t<F>>) {
            if (!f) return;
        }

        using Stored = impl_t<FD>;
        static_assert(sizeof(Stored) <= sbo_size && alignof(Stored) <= alignof(max_align_t));

        Stored::construct(buffer, FWD(f));
        cache   = &Stored::cache;
        manager = &Stored::manager;
    }

    // NOLINTNEXTLINE
    function& operator=(function const& o) {
        function tmp(o);
        *this = std::move(tmp);
        return *this;
    }

    function& operator=(function&& o) noexcept {
        if (this != &o) {
            manager(__func_opcode_t::dtor, buffer, nullptr);
            o.manager(__func_opcode_t::move, buffer, o.buffer);
            manager = std::exchange(o.manager, &default_manager);
            cache   = std::exchange(o.cache, &default_cache);
        }
        return *this;
    }

    function& operator=(nullptr_t) noexcept {
        manager(__func_opcode_t::dtor, buffer, nullptr);
        cache   = &default_cache;
        manager = &default_manager;
        return *this;
    }

    template<class F> requires is_invocable_r_v<R, decay_t<F>&, As...> function& operator=(F&& f) {
        function tmp(FWD(f));
        *this = std::move(tmp);
        return *this;
    }
    template<class F> function& operator=(reference_wrapper<F> f) noexcept {
        function tmp(f);
        *this = std::move(tmp);
        return *this;
    }

    ~function() { manager(__func_opcode_t::dtor, buffer, nullptr); }

    // [func.wrap.func.mod], function modifiers
    void swap(function& o) noexcept {
        if (this == &o) return;
        alignas(max_align_t) byte tmp[sbo_size];
        manager(__func_opcode_t::move, tmp, buffer);
        o.manager(__func_opcode_t::move, buffer, o.buffer);
        manager(__func_opcode_t::move, o.buffer, tmp);

        std::swap(cache, o.cache);
        std::swap(manager, o.manager);
    }

    // [func.wrap.func.cap], function capacity
    explicit operator bool() const noexcept { return manager != &default_manager; }

    // [func.wrap.func.inv], function invocation
    R operator()(As... as) const { return cache(FWD(as)..., buffer); }

    // [func.wrap.func.targ], function target access
    type_info const& target_type() const noexcept {
        type_info const* ret;
        manager(__func_opcode_t::type, static_cast<void*>(&ret), nullptr);
        return *ret;
    }
    template<class T> T* target() noexcept {
        T const* p = const_cast<function const&>(*this).target<T>();
        if constexpr (!is_same_v<T, T const>)
            return const_cast<T*>(p);
        else
            return p;
    }
    template<class T> T const* target() const noexcept {
        T const* ret = nullptr;
        __target_param param{.buffer = buffer, .type = &typeid(T)};
        manager(__func_opcode_t::value, &ret, &param);
        return ret;
    }

private:
    static constexpr size_t sbo_size = 2 * sizeof(void*);
    using manager_t                  = void (*)(__func_opcode_t, void*, void*);
    using callfunc_t                 = R (*)(__forward_keep_trivial_param_t<As>..., void*);

    [[noreturn]] static R default_cache(__forward_keep_trivial_param_t<As>..., void*) {
        _THROW(bad_function_call());
    }
    static void default_manager(__func_opcode_t op, void* p1, void*) {
        using enum __func_opcode_t;
        switch (op) {
        case type: *static_cast<type_info const**>(p1) = &typeid(void); break;
        default: break;
        }
    }

    alignas(max_align_t) mutable byte buffer[sbo_size];
    callfunc_t cache  = &default_cache;
    manager_t manager = &default_manager;

    struct __target_param {
        void* buffer;
        type_info const* type;
    };

    template<class T> struct impl_t {
        using Stored = unique_ptr<T>;

        static void manager(__func_opcode_t op, void* p1, void* p2) {
            using enum __func_opcode_t;
            switch (op) {
            case dtor: std::launder(static_cast<Stored*>(p1))->~Stored(); break;
            case copy: {
                T const& src = **std::launder(static_cast<Stored*>(p2));
                ::new (p1) Stored(std::make_unique<T>(src));
                break;
            }
            case move: {
                Stored& src = *std::launder(static_cast<Stored*>(p2));
                ::new (p1) Stored(std::move(src));
                src.~Stored();
                break;
            }
            case type: *static_cast<type_info const**>(p1) = &typeid(T); break;
            case value: {
                auto& param = *static_cast<__target_param const*>(p2);
                if (*param.type == typeid(T))
                    *static_cast<T const**>(p1) =
                        std::launder(static_cast<Stored*>(param.buffer))->get();
                break;
            }
            default: std::unreachable();
            }
        }

        static R cache(__forward_keep_trivial_param_t<As>... as, void* buf) {
            auto& obj = **std::launder(static_cast<Stored*>(buf));
            return std::invoke_r<R>(obj, FWD(as)...);
        }

        static void construct(void* p, auto&&... as) {
            ::new (p) Stored(std::make_unique<T>(FWD(as)...));
        }
    };

    template<class T> requires(sizeof(T) <= sbo_size) && (alignof(T) <= alignof(max_align_t))
                           && is_nothrow_move_constructible_v<T> struct impl_t<T> {
        static void manager(__func_opcode_t op, void* p1, void* p2) {
            using enum __func_opcode_t;
            switch (op) {
            case dtor: std::launder(static_cast<T*>(p1))->~T(); break;
            case copy: {
                T const& src = *std::launder(static_cast<T*>(p2));
                ::new (p1) T(src);
                break;
            }
            case move: {
                T& src = *std::launder(static_cast<T*>(p2));
                ::new (p1) T(std::move(src));
                src.~T();
                break;
            }
            case type: *static_cast<type_info const**>(p1) = &typeid(T); break;
            case value: {
                auto& param = *static_cast<__target_param const*>(p2);
                if (*param.type == typeid(T))
                    *static_cast<T const**>(p1) = std::launder(static_cast<T*>(param.buffer));
                break;
            }
            default: std::unreachable();
            }
        }

        static R cache(__forward_keep_trivial_param_t<As>... as, void* buf) {
            auto& obj = *std::launder(static_cast<T*>(buf));
            return std::invoke_r<R>(obj, FWD(as)...);
        }

        static void construct(void* p, auto&&... as) { ::new (p) T(FWD(as)...); }
    };
};

template<class R, class... As> void swap(function<R(As...)>& a, function<R(As...)>& b) noexcept {
    a.swap(b);
}

template<class R, class... ArgTypes>
bool operator==(function<R(ArgTypes...)> const& f, nullptr_t) noexcept {
    return !f;
}

// (16.2) Static member function: R(*)(A...) noexcept_opt
template<class F, class R, class... As> requires __is_static_call_op<F, R (*)(As...)>
auto __function_deduction_guide(R (*)(As...)) -> R (*)(As...);

template<class F, class R, class... As> requires __is_static_call_op<F, R (*)(As...) noexcept>
auto __function_deduction_guide(R (*)(As...) noexcept) -> R (*)(As...);

// (16.1) Non-static explicit-object member function: R(*)(G, A...) noexcept_opt
template<class F, class R, class G, class... As> requires(!__is_static_call_op<F, R (*)(G, As...)>)
auto __function_deduction_guide(R (*)(G, As...)) -> R (*)(As...);

template<class F, class R, class G, class... As>
requires(!__is_static_call_op<F, R (*)(G, As...) noexcept>)
auto __function_deduction_guide(R (*)(G, As...) noexcept) -> R (*)(As...);

// (16.1) Non-static member function: R(G::*)(A...) cv &_opt noexcept_opt
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...)) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) volatile) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) volatile noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const volatile) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const volatile noexcept) -> R (*)(As...);

template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) &) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) & noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const&) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const& noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) volatile&) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) volatile& noexcept) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const volatile&) -> R (*)(As...);
template<class F, class R, class G, class... As>
auto __function_deduction_guide(R (G::*)(As...) const volatile& noexcept) -> R (*)(As...);

// Function pointer deduction guide ([func.wrap.func.con] p15)
template<class R, class... As> function(R (*)(As...)) -> function<R(As...)>;
template<class R, class... As> function(R (*)(As...) noexcept) -> function<R(As...)>;

// Functor / lambda deduction guide ([func.wrap.func.con] p16)
template<class F> requires requires { __function_deduction_guide<F>(&F::operator()); }
function(F) -> function<remove_pointer_t<decltype(__function_deduction_guide<F>(&F::operator()))>>;

}  // namespace std
