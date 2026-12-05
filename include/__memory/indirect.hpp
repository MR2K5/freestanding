#pragma once

#include <compare>
#include <__functional/hash.hpp>
#include <__memory/allocator.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <experimental/scope>
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace std {

template<class T, class Allocator = allocator<T>> class indirect {
    using Atr = allocator_traits<Allocator>;
    static_assert(same_as<typename Atr::value_type, T>, "Allocator type doesn't match");
    static_assert(
        is_object_v<T> && !is_array_v<T> && same_as<T, remove_cv_t<T>> && !same_as<T, in_place_t>
            && !__is_specialization_of_v<in_place_type_t, T>,
        "Invalid type for std::indirect"
    );
    static_assert(__simple_allocator<Allocator>);

    static constexpr bool alloc_eq = Atr::is_always_equal::value;
    static constexpr bool pocca    = Atr::propagate_on_container_copy_assignment::value;
    static constexpr bool pocma    = Atr::propagate_on_container_move_assignment::value;
    static constexpr bool pocs     = Atr::propagate_on_container_swap::value;

public:
    using value_type     = T;
    using allocator_type = Allocator;
    using pointer        = allocator_traits<Allocator>::pointer;
    using const_pointer  = allocator_traits<Allocator>::const_pointer;

    // [indirect.ctor], constructors
    constexpr explicit indirect() requires is_default_constructible_v<Allocator>: alloc() {
        static_assert(is_default_constructible_v<T>);
        __ctor();
    }
    constexpr explicit indirect(allocator_arg_t, Allocator const& a): alloc(a) {
        static_assert(is_default_constructible_v<T>);
        __ctor();
    }

    constexpr indirect(indirect const& other)
        : indirect(allocator_arg, Atr::select_on_container_copy_construction(other.alloc), other) {}

    constexpr indirect(allocator_arg_t, Allocator const& a, indirect const& other): alloc(a) {
        static_assert(is_copy_constructible_v<T>);
        if (!other.valueless_after_move()) __ctor(*other);
    }

    constexpr indirect(indirect&& o) noexcept
        : p(std::exchange(o.p, nullptr)), alloc(std::move(o.alloc)) {}

    constexpr indirect(allocator_arg_t, Allocator const& a, indirect&& o) noexcept(alloc_eq)
        : alloc(a) {
        if (o.valueless_after_move()) return;
        if (alloc_eq || alloc == o.alloc) {
            p = std::exchange(o.p, nullptr);
        } else {
            __ctor(std::move(*o));
            o.__clear();
        }
    }

    template<class U = T> requires(
        !same_as<remove_cvref_t<U>, indirect> && !same_as<remove_cvref_t<U>, in_place_t>
        && is_constructible_v<T, U> && is_default_constructible_v<Allocator>
    ) constexpr explicit indirect(U&& u) {
        __ctor(FWD(u));
    }

    template<class U = T> requires(
        !same_as<remove_cvref_t<U>, indirect> && !same_as<remove_cvref_t<U>, in_place_t>
        && is_constructible_v<T, U>
    )
    constexpr explicit indirect(allocator_arg_t, Allocator const& a, U&& u): alloc(a) {
        __ctor(FWD(u));
    }

    template<class... Us>
    requires is_constructible_v<T, Us...> && is_default_constructible_v<Allocator>
    constexpr explicit indirect(in_place_t, Us&&... us) {
        __ctor(FWD(us)...);
    }

    template<class... Us> requires is_constructible_v<T, Us...>
    constexpr explicit indirect(allocator_arg_t, Allocator const& a, in_place_t, Us&&... us)
        : alloc(a) {
        __ctor(FWD(us)...);
    }

    template<class I, class... Us> requires is_constructible_v<T, initializer_list<I>&, Us...>
                                         && is_default_constructible_v<Allocator>
    constexpr explicit indirect(in_place_t, initializer_list<I> ilist, Us&&... us) {
        __ctor(ilist, FWD(us)...);
    }

    template<class I, class... Us> requires is_constructible_v<T, initializer_list<I>&, Us...>
    constexpr explicit indirect(
        allocator_arg_t, Allocator const& a, in_place_t, initializer_list<I> ilist, Us&&... us
    )
        : alloc(a) {
        __ctor(ilist, FWD(us)...);
    }

    // [indirect.dtor], destructor
    constexpr ~indirect() { __clear(); }

    // [indirect.assign], assignment
    constexpr indirect& operator=(indirect const& other) {
        static_assert(is_copy_assignable_v<T> && is_copy_constructible_v<T>);
        if (this == &other) return *this;

        if (other.valueless_after_move())
            __clear();
        else if (!pocca || alloc_eq || alloc == other.alloc) {
            if (valueless_after_move())
                __ctor(*other);
            else
                **this = *other;
        } else {
            indirect tmp(allocator_arg, other.alloc, other);
            __clear();
            p = std::exchange(tmp.p, nullptr);
        }

        if constexpr (pocca) alloc = other.alloc;
        return *this;
    }

    constexpr indirect& operator=(indirect&& other) noexcept(pocma || alloc_eq) {
        static_assert(pocma || alloc_eq || is_move_constructible_v<T>);
        if (this == &other) return *this;

        if (other.valueless_after_move())
            __clear();
        else if (pocma || alloc_eq || alloc == other.alloc) {
            __clear();
            p = std::exchange(other.p, nullptr);
        } else {
            indirect tmp(allocator_arg, alloc, std::move(other));
            __clear();
            p = std::exchange(tmp.p, nullptr);
        }

        if constexpr (pocma) alloc = std::move(other.alloc);
        return *this;
    }

    template<class U = T> requires(
        !same_as<remove_cvref_t<U>, indirect> && is_constructible_v<T, U> && is_assignable_v<T&, U>
    )
    constexpr indirect& operator=(U&& u) {
        if (valueless_after_move())
            __ctor(FWD(u));
        else
            **this = FWD(u);
        return *this;
    }

    // [indirect.obs], observers
    constexpr T const& operator*() const& noexcept {
        assert(!valueless_after_move());
        return *p;
    }
    constexpr T& operator*() & noexcept {
        assert(!valueless_after_move());
        return *p;
    }
    constexpr T const&& operator*() const&& noexcept {
        assert(!valueless_after_move());
        return std::move(*p);
    }
    constexpr T&& operator*() && noexcept {
        assert(!valueless_after_move());
        return std::move(*p);
    }
    constexpr const_pointer operator->() const noexcept {
        assert(!valueless_after_move());
        return p;
    }
    constexpr pointer operator->() noexcept {
        assert(!valueless_after_move());
        return p;
    }
    constexpr bool valueless_after_move() const noexcept { return p == nullptr; }
    constexpr allocator_type get_allocator() const noexcept { return alloc; }

    // [indirect.swap], swap
    constexpr void swap(indirect& other) noexcept(pocs || alloc_eq) {
        if constexpr (pocs)
            static_assert(swappable<Allocator>);
        else
            assert(alloc == other.alloc);

        using std::swap;
        swap(p, other.p);
        if constexpr (pocs) swap(alloc, other.alloc);
    }
    friend constexpr void swap(indirect& lhs, indirect& rhs) noexcept(noexcept(lhs.swap(rhs))) {
        lhs.swap(rhs);
    }

    // [indirect.relops], relational operators
    template<class U, class AA>
    friend constexpr bool operator==(indirect const& lhs, indirect<U, AA> const& rhs) noexcept(
        noexcept(bool(*lhs == *rhs))
    ) {
        static_assert(requires {
            { *lhs == *rhs } -> boolean_testable;
        });
        if (lhs.valueless_after_move() || rhs.valueless_after_move())
            return lhs.valueless_after_move() == rhs.valueless_after_move();
        return *lhs == *rhs;
    }

    template<class U, class AA>
    friend constexpr auto operator<=>(indirect const& lhs, indirect<U, AA> const& rhs)
        -> __synth_three_way_result<T, U> {
        if (lhs.valueless_after_move() || rhs.valueless_after_move())
            return !lhs.valueless_after_move() <=> !rhs.valueless_after_move();
        return __synth_three_way(*lhs, *rhs);
    }

    // [indirect.comp.with.t], comparison with T
    template<class U>
    friend constexpr bool
    operator==(indirect const& lhs, U const& rhs) noexcept(noexcept(bool(*lhs == rhs))) {
        static_assert(requires {
            { *lhs == rhs } -> boolean_testable;
        });
        if (lhs.valueless_after_move()) return false;
        return *lhs == rhs;
    }

    template<class U>
    friend constexpr auto operator<=>(indirect const& lhs, U const& rhs)
        -> __synth_three_way_result<T, U> {
        if (lhs.valueless_after_move()) return strong_ordering::less;
        return __synth_three_way(*lhs, rhs);
    }

private:
    pointer p                             = nullptr;
    [[no_unique_address]] Allocator alloc = Allocator();

    constexpr void __ctor(auto&&... as) {
        p = Atr::allocate(alloc, 1);
        experimental::scope_fail _([&] {
            Atr::deallocate(alloc, p, 1);
            p = nullptr;
        });

        Atr::construct(alloc, std::to_address(p), FWD(as)...);
    }

    constexpr void __clear() noexcept {
        if (!valueless_after_move()) {
            Atr::destroy(alloc, std::to_address(p));
            Atr::deallocate(alloc, p, 1);
            p = nullptr;
        }
    }
};

template<class Value> indirect(Value) -> indirect<Value>;
template<class Allocator, class Value>
indirect(allocator_arg_t, Allocator, Value)
    -> indirect<Value, typename allocator_traits<Allocator>::template rebind_alloc<Value>>;

template<class T, class A> requires default_initializable<hash<T>> struct hash<indirect<T, A>> {
    static constexpr size_t
    operator()(indirect<T, A> const& val) noexcept(noexcept(hash<T>()(*val))) {
        if (val.valueless_after_move()) return 562379uz;
        return hash<T>()(*val);
    }
};

}  // namespace std
