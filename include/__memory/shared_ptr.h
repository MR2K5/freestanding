#pragma once

#include <__memory/base.hpp>
#include <__memory/unique_ptr.hpp>
#include <atomic>
#include <compare>
#include <concepts>
#include <cstddef>
#include <experimental/scope>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace std {

// TODO inout_ptr and out_ptr specializations

class bad_weak_ptr: public exception {
public:
    constexpr char const* what() const noexcept override { return "bad_weak_ptr"; }
};

struct __refcount {
    virtual ~__refcount() = default;

    constexpr void __add_shared() noexcept { __shared_count.store_add(1, memory_order::relaxed); }

    constexpr void __remove_shared() noexcept {
        if (__shared_count.fetch_sub(1, memory_order_release) == 0) {
            atomic_thread_fence(memory_order_acquire);
            delete this;
        }
    }

    atomic<size_t> __shared_count = 0;
};

struct __shared_ptr_control_base {
    atomic<ptrdiff_t> __shared_count = 0;
    atomic<ptrdiff_t> __weak_count   = 0;

    constexpr void __add_shared() noexcept { __shared_count.store_add(1, memory_order::relaxed); }
    constexpr void __remove_shared() noexcept {
        if (__shared_count.fetch_sub(1, memory_order_release) == 0) {
            atomic_thread_fence(memory_order_acquire);
            __on_zero_shared();
            __remove_weak();
        }
    }

    constexpr void __add_weak() noexcept { __weak_count.store_add(1, memory_order::relaxed); }
    constexpr void __remove_weak() noexcept {
        if (__weak_count.fetch_sub(1, memory_order_release) == 0) {
            atomic_thread_fence(memory_order_acquire);
            delete this;
        }
    }

    constexpr bool __lock() noexcept {
        ptrdiff_t old = __shared_count.load(memory_order::relaxed);

        while (old != -1) {
            if (__shared_count.compare_exchange_weak(
                    old, old + 1, memory_order::acquire, memory_order::relaxed
                ))
                return true;
        }
        return false;
    }

    constexpr ptrdiff_t __use_count() const noexcept {
        return __shared_count.load(memory_order::relaxed) + 1;
    }

    virtual ~__shared_ptr_control_base()     = default;
    virtual void __on_zero_shared() noexcept = 0;
    virtual constexpr void* __try_get_deleter(type_info const&) noexcept { return nullptr; }
};

// For shared_ptr(ptr, deleter, alloc) construction
template<class Yp, class Del, class AllocToVoid>
struct __sp_default_control: __shared_ptr_control_base {
    constexpr void __on_zero_shared() noexcept override { del_(object_); }
    constexpr void* __try_get_deleter(type_info const& id) noexcept override {
#if _STD_HAS_RTTI
        if (id == typeid(Del)) return std::addressof(del_);
#endif
        return nullptr;
    }

    static constexpr void
    operator delete(__sp_default_control* self, destroying_delete_t) noexcept {
        auto alloc = self->alloc_;
        Atr::destroy(alloc, self);

        using Ptr = Atr::pointer;
        Atr::deallocate(alloc, pointer_traits<Ptr>::pointer_to(*self), 1);
    }

    constexpr __sp_default_control(Yp p, Del d, AllocToVoid a) noexcept
        : object_(p), del_(std::move(d)), alloc_(std::move(a)) {}

    using Atr   = allocator_traits<AllocToVoid>::template rebind_traits<__sp_default_control>;
    using Alloc = Atr::allocator_type;

    Yp object_;
    [[no_unique_address]] Del del_;
    [[no_unique_address]] Alloc alloc_;
};

template<class T> class shared_ptr;

template<class Y, class T>
concept __sp_compatible_with =
    convertible_to<Y*, T*>
    || (is_bounded_array_v<Y> && is_unbounded_array_v<T>
        && same_as<remove_cv_t<remove_extent_t<Y>>, remove_cv_t<remove_extent_t<T>>>
        && convertible_to<remove_extent_t<Y>*, remove_extent_t<T>*>);

template<class T> class weak_ptr {
    template<class> friend class weak_ptr;

public:
    using element_type = remove_extent_t<T>;

    // [util.smartptr.weak.const], constructors
    constexpr weak_ptr() noexcept = default;

    template<__sp_compatible_with<T> Y>
    constexpr weak_ptr(shared_ptr<Y> const& r) noexcept: ptr_(r.ptr_), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_weak();
    }

    constexpr weak_ptr(weak_ptr const& r) noexcept: ptr_(r.ptr_), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_weak();
    }

    template<__sp_compatible_with<T> Y>
    constexpr weak_ptr(weak_ptr<Y> const& r) noexcept: ptr_(r.ptr_), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_weak();
    }

    constexpr weak_ptr(weak_ptr&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)), ctrl_(std::exchange(r.ctrl_, nullptr)) {}

    template<__sp_compatible_with<T> Y>
    constexpr weak_ptr(weak_ptr<Y>&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)), ctrl_(std::exchange(r.ctrl_, nullptr)) {}

    // [util.smartptr.weak.dest], destructor
    constexpr ~weak_ptr() {
        if (ctrl_) ctrl_->__remove_weak();
    }

    // [util.smartptr.weak.assign], assignment
    constexpr weak_ptr& operator=(weak_ptr const& r) noexcept {
        auto(r).swap(*this);
        return *this;
    }
    template<__sp_compatible_with<T> Y>
    constexpr weak_ptr& operator=(weak_ptr<Y> const& r) noexcept {
        weak_ptr(r).swap(*this);
        return *this;
    }
    template<__sp_compatible_with<T> Y>
    constexpr weak_ptr& operator=(shared_ptr<Y> const& r) noexcept {
        weak_ptr(r).swap(*this);
        return *this;
    }

    constexpr weak_ptr& operator=(weak_ptr&& r) noexcept {
        r.swap(*this);
        return *this;
    }

    template<class Y> constexpr weak_ptr& operator=(weak_ptr<Y>&& r) noexcept {
        weak_ptr(std::move(r)).swap(*this);
        return *this;
    }

    // [util.smartptr.weak.mod], modifiers
    constexpr void swap(weak_ptr& r) noexcept {
        std::swap(ptr_, r.ptr_);
        std::swap(ctrl_, r.ctrl_);
    }
    constexpr void reset() noexcept { weak_ptr().swap(*this); }

    // [util.smartptr.weak.obs], observers
    constexpr long use_count() const noexcept { return ctrl_ ? long(ctrl_->__use_count()) : 0l; }
    constexpr bool expired() const noexcept { return use_count() == 0; }
    constexpr shared_ptr<T> lock() const noexcept {
        if (ctrl_ && ctrl_->__lock()) return shared_ptr<T>(ptr_, ctrl_);
        return shared_ptr<T>();
    }

    template<class U> bool owner_before(shared_ptr<U> const& b) const noexcept {
        return std::less()(ctrl_, b.__get_control());
    }
    template<class U> bool owner_before(weak_ptr<U> const& b) const noexcept {
        return std::less()(ctrl_, b.ctrl_);
    }
    size_t owner_hash() const noexcept { return std::hash<__shared_ptr_control_base*>()(ctrl_); }
    template<class U> constexpr bool owner_equal(shared_ptr<U> const& b) const noexcept {
        return ctrl_ == b.__get_control();
    }
    template<class U> constexpr bool owner_equal(weak_ptr<U> const& b) const noexcept {
        return ctrl_ == b.ctrl_;
    }

    constexpr element_type* __get() const noexcept { return ptr_; }
    constexpr __shared_ptr_control_base* __get_control() const noexcept { return ctrl_; }

private:
    element_type* ptr_               = nullptr;
    __shared_ptr_control_base* ctrl_ = nullptr;
};

template<class T> weak_ptr(shared_ptr<T>) -> weak_ptr<T>;

template<class T> constexpr void swap(weak_ptr<T>& a, weak_ptr<T>& b) noexcept {
    a.swap(b);
}

template<class T> class shared_ptr {
    using T_ref = conditional_t<is_void_v<T> || is_array_v<T>, int, T>&;

    template<class Y> static consteval bool __is_ctor_compatible() {
        if constexpr (is_array_v<T>) {
            if constexpr (is_bounded_array_v<T>) {
                return is_convertible_v<Y(*)[extent_v<T>], T*>;
            } else {
                return is_convertible_v<Y(*)[], T*>;
            }
        } else {
            return is_convertible_v<Y*, T*>;
        }
    }

    template<class> friend class weak_ptr;
    template<class> friend class shared_ptr;

public:
    using element_type = remove_extent_t<T>;
    using weak_type    = weak_ptr<T>;

    // [util.smartptr.shared.const], constructors
    constexpr shared_ptr() noexcept = default;
    constexpr shared_ptr(nullptr_t) noexcept: shared_ptr() {}

    template<class Y>
    requires(__is_ctor_compatible<Y>())
         && (is_array_v<T> ? requires(Y* p) { delete[] p; } : requires(Y* p) { delete p; })
    constexpr explicit shared_ptr(Y* p)
        : shared_ptr(p, default_delete<conditional_t<is_array_v<T>, Y[], Y>>(), allocator<void>()) {
        static_assert(requires { sizeof(Y); }, "Y must be complete");
    }

    template<class Y, class D> requires move_constructible<D> && (__is_ctor_compatible<Y>())
    constexpr shared_ptr(Y* p, D d): shared_ptr(p, std::move(d), allocator<void>()) {}

    template<class Y, class D, __simple_allocator A>
    requires move_constructible<D> && (__is_ctor_compatible<Y>())
    constexpr shared_ptr(Y* p, D d, A a) {
        using Ctrl =
            __sp_default_control<Y*, D, typename allocator_traits<A>::template rebind_alloc<void>>;
        using Atr   = allocator_traits<A>::template rebind_traits<Ctrl>;
        using Alloc = Atr::allocator_type;

        Alloc alloc = std::move(a);
        auto ptr    = Atr::allocate(alloc, 1);
        experimental::scope_fail _([&] { Atr::deallocate(alloc, ptr, 1); });

        Atr::construct(alloc, std::to_address(ptr), p, std::move(d), alloc);
        ptr_  = p;
        ctrl_ = std::to_address(ptr);

        if constexpr (!is_array_v<T>) __enable_shared_from_this(p);
    }

    template<move_constructible D>
    constexpr shared_ptr(nullptr_t p, D d): shared_ptr(p, std::move(d), allocator<void>()) {}

    template<move_constructible D, __simple_allocator A>
    constexpr shared_ptr(nullptr_t p, D d, A a) {
        using Ctrl = __sp_default_control<
            nullptr_t, D, typename allocator_traits<A>::template rebind_alloc<void>>;
        using Atr   = allocator_traits<A>::template rebind_traits<Ctrl>;
        using Alloc = Atr::allocator_type;

        Alloc alloc = std::move(a);
        auto ptr    = Atr::allocate(alloc, 1);
        Atr::construct(alloc, std::to_address(ptr), p, std::move(d), alloc);
        ptr_  = p;
        ctrl_ = std::to_address(ptr);
    }

    template<class Y>
    constexpr shared_ptr(shared_ptr<Y> const& r, element_type* p) noexcept
        : ptr_(p), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_shared();
    }
    template<class Y>
    constexpr shared_ptr(shared_ptr<Y>&& r, element_type* p) noexcept
        : ptr_(p), ctrl_(std::exchange(r.ctrl_, nullptr)) {
        r.ptr_ = nullptr;
    }

    constexpr shared_ptr(shared_ptr const& r) noexcept: ptr_(r.ptr_), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_shared();
    }
    constexpr shared_ptr(shared_ptr&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)), ctrl_(std::exchange(r.ctrl_, nullptr)) {}

    template<__sp_compatible_with<T> Y>
    constexpr shared_ptr(shared_ptr<Y> const& r) noexcept: ptr_(r.ptr_), ctrl_(r.ctrl_) {
        if (ctrl_) ctrl_->__add_shared();
    }
    template<__sp_compatible_with<T> Y>
    constexpr shared_ptr(shared_ptr<Y>&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)), ctrl_(std::exchange(r.ctrl_, nullptr)) {}

    template<__sp_compatible_with<T> Y> constexpr explicit shared_ptr(weak_ptr<Y> const& r) {
        ctrl_ = r.__get_control();
        ptr_  = r.__get();
        if (!ctrl_->__lock()) _THROW(bad_weak_ptr());
    }

    template<__sp_compatible_with<T> Y, class D>
    requires convertible_to<typename unique_ptr<Y, D>::pointer, element_type*>
    constexpr shared_ptr(unique_ptr<Y, D>&& r)
        : shared_ptr([&] -> shared_ptr {
              if (r.get() == nullptr)
                  return shared_ptr();
              else if constexpr (is_reference_v<D>) {
                  return shared_ptr(r.release(), std::ref(r.get_deleter()), allocator<void>());
              } else {
                  return shared_ptr(r.release(), std::move(r.get_deleter()), allocator<void>());
              }
          }()) {}

    // [util.smartptr.shared.dest], destructor
    constexpr ~shared_ptr() {
        if (ctrl_) ctrl_->__remove_shared();
    }

    // [util.smartptr.shared.assign], assignment
    constexpr shared_ptr& operator=(shared_ptr const& r) noexcept {
        auto(r).swap(*this);
        return *this;
    }
    template<__sp_compatible_with<T> Y>
    constexpr shared_ptr& operator=(shared_ptr<Y> const& r) noexcept {
        shared_ptr(r).swap(*this);
        return *this;
    }
    constexpr shared_ptr& operator=(shared_ptr&& r) noexcept {
        auto(std::move(r)).swap(*this);
        return *this;
    }
    template<__sp_compatible_with<T> Y>
    constexpr shared_ptr& operator=(shared_ptr<Y>&& r) noexcept {
        shared_ptr(std::move(r)).swap(*this);
        return *this;
    }
    template<class Y, class D> constexpr shared_ptr& operator=(unique_ptr<Y, D>&& r) {
        shared_ptr(std::move(r)).swap(*this);
        return *this;
    }

    // [util.smartptr.shared.mod], modifiers
    constexpr void swap(shared_ptr& r) noexcept {
        std::swap(ptr_, r.ptr_);
        std::swap(ctrl_, r.ctrl_);
    }
    constexpr void reset() noexcept { swap(shared_ptr()); }
    template<__sp_compatible_with<T> Y> constexpr void reset(Y* p) { shared_ptr(p).swap(*this); }
    template<__sp_compatible_with<T> Y, move_constructible D> constexpr void reset(Y* p, D d) {
        shared_ptr(p, std::move(d)).swap(*this);
    }
    template<__sp_compatible_with<T> Y, move_constructible D, __simple_allocator A>
    constexpr void reset(Y* p, D d, A a) {
        shared_ptr(p, std::move(d), std::move(a)).swap(*this);
    }

    // [util.smartptr.shared.obs], observers
    constexpr element_type* get() const noexcept { return ptr_; }

    constexpr T_ref operator*() const noexcept requires(!is_void_v<T> && !is_array_v<T>) {
        assert(ptr_);
        return *ptr_;
    }
    constexpr T* operator->() const noexcept requires(!is_array_v<T>) {
        assert(ptr_);
        return ptr_;
    }

    constexpr element_type& operator[](ptrdiff_t i) const noexcept requires(is_array_v<T>) {
        return ptr_[i];
    }

    constexpr long use_count() const noexcept { return ctrl_ ? long(ctrl_->__use_count()) : 0l; }
    constexpr explicit operator bool() const noexcept { return ptr_ != nullptr; }

    template<class U> bool owner_before(shared_ptr<U> const& b) const noexcept {
        return std::less()(ctrl_, b.ctrl_);
    }
    template<class U> bool owner_before(weak_ptr<U> const& b) const noexcept {
        return std::less()(ctrl_, b.__get_control());
    }
    size_t owner_hash() const noexcept { return std::hash<__shared_ptr_control_base*>()(ctrl_); }
    template<class U> constexpr bool owner_equal(shared_ptr<U> const& b) const noexcept {
        return ctrl_ == b.ctrl_;
    }
    template<class U> constexpr bool owner_equal(weak_ptr<U> const& b) const noexcept {
        return ctrl_ == b.__get_control();
    }

    constexpr __shared_ptr_control_base* __get_control() const noexcept { return ctrl_; }

    constexpr explicit shared_ptr(element_type* p, __shared_ptr_control_base* ctrl) noexcept
        : ptr_(p), ctrl_(ctrl) {}

    constexpr explicit shared_ptr(
        element_type* p, __shared_ptr_control_base* ctrl, true_type
    ) noexcept
        : ptr_(p), ctrl_(ctrl) {
        if constexpr (!is_array_v<T>) __enable_shared_from_this(p);
    }

    template<class Y> constexpr void __enable_shared_from_this(Y* p);

private:
    element_type* ptr_               = nullptr;
    __shared_ptr_control_base* ctrl_ = nullptr;
};

template<class T> shared_ptr(weak_ptr<T>) -> shared_ptr<T>;
template<class T, class D> shared_ptr(unique_ptr<T, D>) -> shared_ptr<T>;

template<class T> constexpr void swap(shared_ptr<T>& a, shared_ptr<T>& b) noexcept {
    a.swap(b);
}

template<class T, class U>
constexpr shared_ptr<T> static_pointer_cast(shared_ptr<U> const& r) noexcept {
    static_assert(requires { static_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(r, static_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class T, class U> constexpr shared_ptr<T> static_pointer_cast(shared_ptr<U>&& r) noexcept {
    static_assert(requires { static_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(std::move(r), static_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class T, class U>
constexpr shared_ptr<T> dynamic_pointer_cast(shared_ptr<U> const& r) noexcept {
    static_assert(requires {
        dynamic_cast<T*>((U*)nullptr);
        dynamic_cast<shared_ptr<T>::element_type*>(r.get());
    });

    auto p = dynamic_cast<shared_ptr<T>::element_type*>(r.get());
    return p ? shared_ptr<T>(r, p) : shared_ptr<T>();
}

template<class T, class U>
constexpr shared_ptr<T> dynamic_pointer_cast(shared_ptr<U>&& r) noexcept {
    static_assert(requires {
        dynamic_cast<T*>((U*)nullptr);
        dynamic_cast<shared_ptr<T>::element_type*>(r.get());
    });

    auto p = dynamic_cast<shared_ptr<T>::element_type*>(r.get());
    return p ? shared_ptr<T>(std::move(r), p) : shared_ptr<T>();
}

template<class T, class U>
constexpr shared_ptr<T> const_pointer_cast(shared_ptr<U> const& r) noexcept {
    static_assert(requires { const_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(r, const_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class T, class U> constexpr shared_ptr<T> const_pointer_cast(shared_ptr<U>&& r) noexcept {
    static_assert(requires { const_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(std::move(r), const_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class T, class U>
constexpr shared_ptr<T> reinterpret_pointer_cast(shared_ptr<U> const& r) noexcept {
    static_assert(requires { reinterpret_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(r, reinterpret_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class T, class U>
constexpr shared_ptr<T> reinterpret_pointer_cast(shared_ptr<U>&& r) noexcept {
    static_assert(requires { reinterpret_cast<T*>((U*)nullptr); });
    return shared_ptr<T>(std::move(r), reinterpret_cast<shared_ptr<T>::element_type*>(r.get()));
}

template<class D, class T> constexpr D* get_deleter(shared_ptr<T> const& p) noexcept {
#if _STD_HAS_RTTI
    auto ctrl = p.__get_control();
    if (ctrl) return static_cast<D*>(ctrl->__try_get_deleter(typeid(D)));
#endif
    return nullptr;
}

template<class T, class U>
constexpr bool operator==(shared_ptr<T> const& a, shared_ptr<U> const& b) noexcept {
    return a.get() == b.get();
}

template<class T> constexpr bool operator==(shared_ptr<T> const& a, nullptr_t) noexcept {
    return !a;
}

template<class T, class U>
constexpr strong_ordering operator<=>(shared_ptr<T> const& a, shared_ptr<U> const& b) noexcept {
    return compare_three_way()(a.get(), b.get());
}

template<class T>
constexpr strong_ordering operator<=>(shared_ptr<T> const& a, nullptr_t) noexcept {
    return compare_three_way()(a.get(), static_cast<shared_ptr<T>::element_type*>(nullptr));
}

template<class T = void> struct owner_less;

template<class T> struct owner_less<shared_ptr<T>> {
    bool operator()(shared_ptr<T> const& x, shared_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
    bool operator()(shared_ptr<T> const& x, weak_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
    bool operator()(weak_ptr<T> const& x, shared_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
};

template<class T> struct owner_less<weak_ptr<T>> {
    bool operator()(weak_ptr<T> const& x, weak_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
    bool operator()(shared_ptr<T> const& x, weak_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
    bool operator()(weak_ptr<T> const& x, shared_ptr<T> const& y) const noexcept {
        return x.owner_before(y);
    }
};

template<> struct owner_less<void> {
    template<class T, class U>
    bool operator()(shared_ptr<T> const& x, shared_ptr<U> const& y) const noexcept {
        return x.owner_before(y);
    }
    template<class T, class U>
    bool operator()(shared_ptr<T> const& x, weak_ptr<U> const& y) const noexcept {
        return x.owner_before(y);
    }
    template<class T, class U>
    bool operator()(weak_ptr<T> const& x, shared_ptr<U> const& y) const noexcept {
        return x.owner_before(y);
    }
    template<class T, class U>
    bool operator()(weak_ptr<T> const& x, weak_ptr<U> const& y) const noexcept {
        return x.owner_before(y);
    }

    using is_transparent = void;
};

struct owner_hash {
    template<class T> size_t operator()(shared_ptr<T> const& x) const noexcept {
        return x.owner_hash();
    }

    template<class T> size_t operator()(weak_ptr<T> const& x) const noexcept {
        return x.owner_hash();
    }

    using is_transparent = void;
};

struct owner_equal {
    template<class T, class U>
    constexpr bool operator()(shared_ptr<T> const& x, shared_ptr<U> const& y) const noexcept {
        return x.owner_equal(y);
    }
    template<class T, class U>
    constexpr bool operator()(shared_ptr<T> const& x, weak_ptr<U> const& y) const noexcept {
        return x.owner_equal(y);
    }
    template<class T, class U>
    constexpr bool operator()(weak_ptr<T> const& x, shared_ptr<U> const& y) const noexcept {
        return x.owner_equal(y);
    }
    template<class T, class U>
    constexpr bool operator()(weak_ptr<T> const& x, weak_ptr<U> const& y) const noexcept {
        return x.owner_equal(y);
    }

    using is_transparent = void;
};

template<class T> class enable_shared_from_this {
protected:
    constexpr enable_shared_from_this() noexcept = default;
    constexpr enable_shared_from_this(enable_shared_from_this const&) noexcept: weak_this_() {}
    constexpr enable_shared_from_this& operator=(enable_shared_from_this const&) noexcept {
        return *this;
    }
    constexpr ~enable_shared_from_this() = default;

public:
    constexpr shared_ptr<T> shared_from_this() { return shared_ptr(weak_this_); }
    constexpr shared_ptr<T const> shared_from_this() const {
        return shared_ptr<T const>(weak_this_);
    }
    constexpr weak_ptr<T> weak_from_this() noexcept { return weak_this_; }
    constexpr weak_ptr<T const> weak_from_this() const noexcept { return weak_this_; }

private:
    mutable weak_ptr<T> weak_this_;
    template<class> friend class shared_ptr;
};

template<class T> template<class Y> constexpr void shared_ptr<T>::__enable_shared_from_this(Y* p) {
    if constexpr (requires {
                      []<class U>(enable_shared_from_this<U>*) {
                      }(p);
                  }) {
        if (p && p->weak_this_.expired())
            p->weak_this_ = shared_ptr<remove_cv_t<Y>>(*this, const_cast<remove_cv_t<Y>*>(p));
    }
}

template<class T> struct hash<shared_ptr<T>> {
    static size_t operator()(shared_ptr<T> const& x) noexcept {
        return hash<typename shared_ptr<T>::element_type*>()(x.get());
    }
};

template<class T, class AllocToT> struct __sp_alloc_shared_single: __shared_ptr_control_base {
    constexpr void __on_zero_shared() noexcept override {
        TAtr::destroy(talloc_, std::addressof(object_));
    }

    static constexpr void
    operator delete(__sp_alloc_shared_single* self, destroying_delete_t) noexcept {
        SelfAlloc alloc = self->talloc_;
        SelfAtr::destroy(alloc, self);
        SelfAtr::deallocate(alloc, pointer_traits<typename SelfAtr::pointer>::pointer_to(self), 1);
    }

    constexpr __sp_alloc_shared_single(AllocToT a, auto&&... args): talloc_(std::move(a)) {
        TAtr::construct(talloc_, get_ptr(), FWD(args)...);
    }

    using TAtr      = allocator_traits<AllocToT>;
    using SelfAtr   = TAtr::template rebind_traits<__sp_alloc_shared_single>;
    using SelfAlloc = SelfAtr::allocator_type;

    constexpr T* get_ptr() noexcept { return std::addressof(object_); }

    union {
        T object_;
    };
    [[no_unique_address]] AllocToT talloc_;
};

template<class T, class... Args> requires(!is_array_v<T>)
constexpr shared_ptr<T> make_shared(Args&&... args) {
    return allocate_shared(allocator<T>(), FWD(args)...);
}

template<class T, class A, class... Args> requires(!is_array_v<T>)
constexpr shared_ptr<T> allocate_shared(A const& a, Args&&... args) {
    using TA                            = allocator_traits<A>::template rebind_alloc<T>;
    using Ctrl                          = __sp_alloc_shared_single<T, TA>;
    using CtrlAtr                       = allocator_traits<A>::template rebind_traits<Ctrl>;
    typename CtrlAtr::allocator_type ca = a;

    auto ptr = CtrlAtr::allocate(ca, 1);
    experimental::scope_fail _([&] { CtrlAtr::deallocate(ca, ptr, 1); });

    CtrlAtr::construct(ca, std::to_address(ptr), TA(a), FWD(args)...);
    Ctrl* p2 = std::to_address(ptr);

    return shared_ptr<T>(p2->get_ptr(), p2, true_type());
}

// TODO shared_ptr array forms

template<class T, class AllocToT> struct __sp_array_control: __shared_ptr_control_base {

    using TAtr = allocator_traits<AllocToT>;

    [[no_unique_address]] AllocToT talloc_;
    remove_all_extents_t<T>* array_;
};

}  // namespace std
