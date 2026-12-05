#include <array>
#include <concepts>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>

#include "gtest.hpp"
#include "tests.hpp"

namespace {

int free_add(int a, int b) { return a + b; }
int free_noexcept(int x) noexcept { return x * 2; }
int free_returns_int() { return 123; }

struct TrackedFunctor {
    int id;
    int* alive_count;
    int* copy_count;
    int* move_count;

    TrackedFunctor(int i, int* alive, int* copies, int* moves)
        : id(i), alive_count(alive), copy_count(copies), move_count(moves) {
        ++(*alive_count);
    }

    TrackedFunctor(TrackedFunctor const& o)
        : id(o.id), alive_count(o.alive_count), copy_count(o.copy_count), move_count(o.move_count) {
        ++(*alive_count);
        ++(*copy_count);
    }

    TrackedFunctor(TrackedFunctor&& o) noexcept
        : id(o.id), alive_count(o.alive_count), copy_count(o.copy_count), move_count(o.move_count) {
        o.id = -1;
        ++(*alive_count);
        ++(*move_count);
    }

    TrackedFunctor& operator=(TrackedFunctor const&) = delete;
    TrackedFunctor& operator=(TrackedFunctor&&)      = delete;

    ~TrackedFunctor() { --(*alive_count); }

    int operator()(int x) const { return id + x; }
};

struct LargeFunctor {
    std::array<int, 32> data{};
    int* alive_count;

    LargeFunctor(int v, int* alive) : alive_count(alive) {
        data.fill(v);
        ++(*alive_count);
    }
    LargeFunctor(LargeFunctor const& o) : data(o.data), alive_count(o.alive_count) {
        ++(*alive_count);
    }
    LargeFunctor(LargeFunctor&& o) noexcept : data(o.data), alive_count(o.alive_count) {
        ++(*alive_count);
    }
    ~LargeFunctor() { --(*alive_count); }

    int operator()(int idx) const { return data[static_cast<std::size_t>(idx)]; }
};

struct ThrowingCopyFunctor {
    int val;
    bool should_throw;

    ThrowingCopyFunctor(int v, bool t) : val(v), should_throw(t) {}
    ThrowingCopyFunctor(ThrowingCopyFunctor const& o) : val(o.val), should_throw(o.should_throw) {
        if (should_throw) throw 42;
    }
    ThrowingCopyFunctor(ThrowingCopyFunctor&& o) noexcept
        : val(o.val), should_throw(o.should_throw) {}

    int operator()() const { return val; }
};

// Exhaustive CV / ref / noexcept member functions & member objects
struct MemberHost {
    int base = 10;

    int plain(int x) { return base + x; }
    int plain_nx(int x) noexcept { return base + x + 1; }
    int c_qual(int x) const { return base + x + 2; }
    int c_qual_nx(int x) const noexcept { return base + x + 3; }
    int v_qual(int x) volatile { return base + x + 4; }
    int v_qual_nx(int x) volatile noexcept { return base + x + 5; }
    int cv_qual(int x) const volatile { return base + x + 6; }
    int cv_qual_nx(int x) const volatile noexcept { return base + x + 7; }

    int lref(int x) & { return base + x + 10; }
    int lref_nx(int x) & noexcept { return base + x + 11; }
    int clref(int x) const& { return base + x + 12; }
    int clref_nx(int x) const& noexcept { return base + x + 13; }
    int vlref(int x) volatile& { return base + x + 14; }
    int vlref_nx(int x) volatile& noexcept { return base + x + 15; }
    int cvlref(int x) const volatile& { return base + x + 16; }
    int cvlref_nx(int x) const volatile& noexcept { return base + x + 17; }

    int rref(int x) && { return base + x + 20; }
    int rref_nx(int x) && noexcept { return base + x + 21; }
    int crref(int x) const&& { return base + x + 22; }
    int crref_nx(int x) const&& noexcept { return base + x + 23; }
};

// Callables for CTAD ([func.wrap.func.con] p16.1 & p16.2)
struct CtadPlain {
    int operator()(int x) { return x; }
};
struct CtadPlainNx {
    int operator()(int x) noexcept { return x; }
};
struct CtadConst {
    int operator()(int x) const { return x; }
};
struct CtadConstNx {
    int operator()(int x) const noexcept { return x; }
};
struct CtadVolatile {
    int operator()(int x) volatile { return x; }
};
struct CtadVolatileNx {
    int operator()(int x) volatile noexcept { return x; }
};
struct CtadConstVolatile {
    int operator()(int x) const volatile { return x; }
};
struct CtadConstVolatileNx {
    int operator()(int x) const volatile noexcept { return x; }
};
struct CtadLref {
    int operator()(int x) & { return x; }
};
struct CtadLrefNx {
    int operator()(int x) & noexcept { return x; }
};
struct CtadConstLref {
    int operator()(int x) const& { return x; }
};
struct CtadConstLrefNx {
    int operator()(int x) const& noexcept { return x; }
};
struct CtadVolatileLref {
    int operator()(int x) volatile& { return x; }
};
struct CtadVolatileLrefNx {
    int operator()(int x) volatile& noexcept { return x; }
};
struct CtadConstVolatileLref {
    int operator()(int x) const volatile& { return x; }
};
struct CtadConstVolatileLrefNx {
    int operator()(int x) const volatile& noexcept { return x; }
};

// Explicit object parameter (C++23 deducing this, [func.wrap.func.con] p16.1)
struct CtadExplicitThisVal {
    int factor = 2;
    int operator()(this CtadExplicitThisVal self, int x) { return self.factor * x; }
};
struct CtadExplicitThisConstRef {
    int factor = 3;
    int operator()(this CtadExplicitThisConstRef const& self, int x) { return self.factor * x; }
};
struct CtadExplicitThisRefNx {
    int factor = 4;
    int operator()(this CtadExplicitThisRefNx& self, int x) noexcept { return self.factor * x; }
};

// Static operator() (C++23, [func.wrap.func.con] p16.2)
struct StaticCallOp {
    static int operator()(int a, int b) { return a * b; }
};
struct StaticCallOpNx {
    static int operator()(int a, int b) noexcept { return a + b; }
};

// Non-deducible callables for CTAD negative SFINAE checks
struct NonCallable {};
struct OverloadedCallOp {
    int operator()(int) const { return 1; }
    double operator()(double) const { return 2.0; }
};
struct TemplateCallOp {
    template<class T> T operator()(T x) const { return x; }
};
struct RrefOnlyCallOp {
    int operator()(int x) && { return x; }
};

template<class T>
concept CanCtadFunction = requires(T t) { std::function(t); };

}  // namespace

// [func.wrap.func.general] Types and noexcept specifications across the whole API
TEST(function, general_types_and_noexcept_specs) {
    using Fn = std::function<double(int, char)>;
    CHECK_TRUE((std::is_same_v<Fn::result_type, double>));

    // Special member functions & nullptr overloads
    CHECK_TRUE(std::is_nothrow_default_constructible_v<Fn>);
    CHECK_TRUE((std::is_nothrow_constructible_v<Fn, std::nullptr_t>));
    CHECK_TRUE(std::is_nothrow_move_constructible_v<Fn>);
    CHECK_TRUE((std::is_nothrow_assignable_v<Fn&, std::nullptr_t>));
    CHECK_TRUE((std::is_nothrow_assignable_v<Fn&, std::reference_wrapper<int(int, char)>>));
    CHECK_TRUE(std::is_nothrow_swappable_v<Fn>);

    // Const observer & capacity noexcept guarantees
    Fn f;
    Fn const& cf = f;
    CHECK_TRUE(noexcept(static_cast<bool>(cf)));
    CHECK_TRUE(noexcept(cf.target_type()));
    CHECK_TRUE(noexcept(f.target<int (*)(int, char)>()));
    CHECK_TRUE(noexcept(cf.target<int (*)(int, char)>()));
    CHECK_TRUE(noexcept(cf == nullptr));
    CHECK_TRUE(noexcept(nullptr == cf));
    CHECK_TRUE(noexcept(cf != nullptr));
    CHECK_TRUE(noexcept(nullptr != cf));
    CHECK_TRUE(noexcept(f.swap(f)));
    CHECK_TRUE(noexcept(swap(f, f)));

    // invocation must NOT be noexcept (can throw bad_function_call or target exception)
    CHECK_FALSE(noexcept(cf(1, 'a')));
}

// [func.wrap.func.con] p1-2 Default and nullptr constructors
TEST(function, default_and_nullptr_construction) {
    std::function<int(int, int)> f1;
    CHECK_FALSE(static_cast<bool>(f1));
    CHECK_TRUE(f1 == nullptr);
    CHECK_TRUE(nullptr == f1);
    CHECK_FALSE(f1 != nullptr);
    CHECK_FALSE(nullptr != f1);
    CHECK_TRUE(f1.target_type() == typeid(void));

    std::function<int(int, int)> f2(nullptr);
    CHECK_FALSE(static_cast<bool>(f2));
    CHECK_TRUE(f2 == nullptr);
    CHECK_TRUE(f2.target_type() == typeid(void));
}

// [func.wrap.func.con] p3-4 Copy constructor
TEST(function, copy_construction) {
    std::function<int(int)> empty1;
    std::function<int(int)> empty2(empty1);
    CHECK_FALSE(static_cast<bool>(empty2));
    CHECK_TRUE(empty2 == nullptr);

    int alive = 0, copies = 0, moves = 0;
    {
        std::function<int(int)> f1(TrackedFunctor{10, &alive, &copies, &moves});
        CHECK_EQ(alive, 1);

        std::function<int(int)> f2(f1);
        CHECK_EQ(alive, 2);
        CHECK_TRUE(static_cast<bool>(f1));
        CHECK_TRUE(static_cast<bool>(f2));
        CHECK_EQ(f1(5), 15);
        CHECK_EQ(f2(5), 15);
    }
    CHECK_EQ(alive, 0);

    {
        std::function<int(int)> l1(LargeFunctor{99, &alive});
        CHECK_EQ(alive, 1);

        std::function<int(int)> l2(l1);
        CHECK_EQ(alive, 2);
        CHECK_EQ(l1(0), 99);
        CHECK_EQ(l2(31), 99);
    }
    CHECK_EQ(alive, 0);

    std::function<int(int, int)> fp(&free_add);
    std::function<int(int, int)> fp_copy(fp);
    CHECK_EQ(fp_copy(3, 4), 7);
}

// [func.wrap.func.con] p6 Move constructor
TEST(function, move_construction) {
    std::function<int(int)> empty1;
    std::function<int(int)> empty2(std::move(empty1));
    CHECK_FALSE(static_cast<bool>(empty2));

    int alive = 0, copies = 0, moves = 0;
    {
        std::function<int(int)> f1(TrackedFunctor{20, &alive, &copies, &moves});
        int copies_before = copies;

        std::function<int(int)> f2(std::move(f1));
        CHECK_EQ(copies, copies_before);
        CHECK_EQ(alive, 1);
        CHECK_TRUE(static_cast<bool>(f2));
        CHECK_EQ(f2(7), 27);
    }
    CHECK_EQ(alive, 0);

    {
        std::function<int(int)> l1(LargeFunctor{55, &alive});
        std::function<int(int)> l2(std::move(l1));
        CHECK_EQ(alive, 1);
        CHECK_TRUE(static_cast<bool>(l2));
        CHECK_EQ(l2(10), 55);
    }
    CHECK_EQ(alive, 0);
}

// [func.wrap.func.con] p8-14 Callable constructor constraints and null target postconditions
TEST(function, callable_constructor_constraints_and_null_targets) {
    CHECK_FALSE((std::is_constructible_v<std::function<int(int)>, NonCallable>));
    CHECK_FALSE((std::is_constructible_v<std::function<int(int)>, int (*)(int, int)>));
    CHECK_TRUE((std::is_constructible_v<std::function<void()>, int (*)()>));
    CHECK_TRUE((std::is_constructible_v<std::function<long(int)>, int (*)(int)>));

    // (12.1) Null function pointer -> !*this
    int (*null_fp)(int, int) = nullptr;
    std::function<int(int, int)> f_null_fp(null_fp);
    CHECK_FALSE(static_cast<bool>(f_null_fp));
    CHECK_TRUE(f_null_fp == nullptr);
    CHECK_TRUE(f_null_fp.target_type() == typeid(void));

    // (12.2) Null member function pointer and null member data pointer -> !*this
    int (MemberHost::*null_mfp)(int) const = nullptr;
    std::function<int(MemberHost const&, int)> f_null_mfp(null_mfp);
    CHECK_FALSE(static_cast<bool>(f_null_mfp));
    CHECK_TRUE(f_null_mfp == nullptr);

    int MemberHost::*null_mdp = nullptr;
    std::function<int(MemberHost const&)> f_null_mdp(null_mdp);
    CHECK_FALSE(static_cast<bool>(f_null_mdp));
    CHECK_TRUE(f_null_mdp == nullptr);

    // (12.3) Empty specialization of std::function -> !*this
    std::function<int(int, int)> empty_other;
    std::function<long(int, int)> f_from_empty(empty_other);
    CHECK_FALSE(static_cast<bool>(f_from_empty));
    CHECK_TRUE(f_from_empty == nullptr);
    CHECK_TRUE(f_from_empty.target_type() == typeid(void));

    // Non-empty compatible specialization of std::function -> wraps it
    std::function<int(int, int)> valid_other(&free_add);
    std::function<long(int, int)> f_from_valid(valid_other);
    CHECK_TRUE(static_cast<bool>(f_from_valid));
    CHECK_EQ(f_from_valid(4, 6), 10L);
}

// [func.wrap.func.con] p15-18 Complete CTAD coverage
TEST(function, deduction_guides) {
    // p15: Function pointers (throwing and noexcept strip noexcept in deduced signature)
    std::function f_ptr(&free_add);
    CHECK_TRUE((std::is_same_v<decltype(f_ptr), std::function<int(int, int)>>));
    CHECK_EQ(f_ptr(2, 3), 5);

    std::function f_nx_ptr(&free_noexcept);
    CHECK_TRUE((std::is_same_v<decltype(f_nx_ptr), std::function<int(int)>>));
    CHECK_EQ(f_nx_ptr(6), 12);

    // p16.1: All cv & lvalue-ref & noexcept combinations on non-static operator()
    std::function d1  = CtadPlain{};
    std::function d2  = CtadPlainNx{};
    std::function d3  = CtadConst{};
    std::function d4  = CtadConstNx{};
    std::function d5  = CtadVolatile{};
    std::function d6  = CtadVolatileNx{};
    std::function d7  = CtadConstVolatile{};
    std::function d8  = CtadConstVolatileNx{};
    std::function d9  = CtadLref{};
    std::function d10 = CtadLrefNx{};
    std::function d11 = CtadConstLref{};
    std::function d12 = CtadConstLrefNx{};
    std::function d13 = CtadVolatileLref{};
    std::function d14 = CtadVolatileLrefNx{};
    std::function d15 = CtadConstVolatileLref{};
    std::function d16 = CtadConstVolatileLrefNx{};

    CHECK_TRUE((std::is_same_v<decltype(d1), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d2), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d3), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d4), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d5), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d6), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d7), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d8), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d9), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d10), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d11), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d12), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d13), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d14), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d15), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d16), std::function<int(int)>>));
    CHECK_EQ(d16(42), 42);

    // p16.1: Explicit object parameter (deducing this)
    std::function d_exp_val  = CtadExplicitThisVal{2};
    std::function d_exp_cref = CtadExplicitThisConstRef{3};
    std::function d_exp_ref  = CtadExplicitThisRefNx{4};
    CHECK_TRUE((std::is_same_v<decltype(d_exp_val), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d_exp_cref), std::function<int(int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d_exp_ref), std::function<int(int)>>));
    CHECK_EQ(d_exp_val(5), 10);
    CHECK_EQ(d_exp_cref(5), 15);
    CHECK_EQ(d_exp_ref(5), 20);

    // p16.2: Static operator() (throwing and noexcept)
    std::function d_stat    = StaticCallOp{};
    std::function d_stat_nx = StaticCallOpNx{};
    CHECK_TRUE((std::is_same_v<decltype(d_stat), std::function<int(int, int)>>));
    CHECK_TRUE((std::is_same_v<decltype(d_stat_nx), std::function<int(int, int)>>));
    CHECK_EQ(d_stat(3, 7), 21);
    CHECK_EQ(d_stat_nx(3, 7), 10);

    // Capturing lambda
    int captured = 5;
    std::function f_lambda = [&](double x) -> int { return captured + static_cast<int>(x); };
    CHECK_TRUE((std::is_same_v<decltype(f_lambda), std::function<int(double)>>));
    CHECK_EQ(f_lambda(4.0), 9);

    // Negative SFINAE checks (must not produce hard errors)
    CHECK_FALSE(CanCtadFunction<NonCallable>);
    CHECK_FALSE(CanCtadFunction<OverloadedCallOp>);
    CHECK_FALSE(CanCtadFunction<TemplateCallOp>);
    CHECK_FALSE(CanCtadFunction<RrefOnlyCallOp>);
}

// [func.wrap.func.inv] Static call ops, member function pointers, member object pointers
TEST(function, static_call_ops_and_member_pointers) {
    // Static call operator stored and invoked directly
    std::function<int(int, int)> f_stat(StaticCallOp{});
    std::function<int(int, int)> f_stat_nx(StaticCallOpNx{});
    CHECK_EQ(f_stat(4, 5), 20);
    CHECK_EQ(f_stat_nx(4, 5), 9);
    CHECK_TRUE(f_stat.target_type() == typeid(StaticCallOp));

    // Member object pointers (lvalue, const lvalue, rvalue, pointer, reference_wrapper)
    MemberHost host{10};
    MemberHost const chost{20};
    MemberHost* host_ptr = &host;

    std::function<int&(MemberHost&)> mdp_mut(&MemberHost::base);
    mdp_mut(host) = 50;
    CHECK_EQ(host.base, 50);

    std::function<int const&(MemberHost const&)> mdp_const(&MemberHost::base);
    CHECK_EQ(mdp_const(chost), 20);
    CHECK_EQ(mdp_const(host), 50);

    std::function<int(MemberHost&&)> mdp_rval(&MemberHost::base);
    CHECK_EQ(mdp_rval(MemberHost{77}), 77);

    std::function<int&(MemberHost*)> mdp_ptr(&MemberHost::base);
    mdp_ptr(host_ptr) = 60;
    CHECK_EQ(host.base, 60);

    std::function<int&(std::reference_wrapper<MemberHost>)> mdp_ref(&MemberHost::base);
    mdp_ref(std::ref(host)) = 65;
    CHECK_EQ(host.base, 65);

    // Member function pointers across CV / ref / noexcept qualifiers & receiver forms
    host.base = 10;
    std::function<int(MemberHost&, int)> m_plain(&MemberHost::plain);
    std::function<int(MemberHost&, int)> m_plain_nx(&MemberHost::plain_nx);
    std::function<int(MemberHost const&, int)> m_c(&MemberHost::c_qual);
    std::function<int(MemberHost const&, int)> m_c_nx(&MemberHost::c_qual_nx);
    std::function<int(MemberHost volatile&, int)> m_v(&MemberHost::v_qual);
    std::function<int(MemberHost volatile&, int)> m_v_nx(&MemberHost::v_qual_nx);
    std::function<int(MemberHost const volatile&, int)> m_cv(&MemberHost::cv_qual);
    std::function<int(MemberHost const volatile&, int)> m_cv_nx(&MemberHost::cv_qual_nx);

    CHECK_EQ(m_plain(host, 1), 11);
    CHECK_EQ(m_plain_nx(host, 1), 12);
    CHECK_EQ(m_c(chost, 1), 23);
    CHECK_EQ(m_c_nx(chost, 1), 24);
    CHECK_EQ(m_v(host, 1), 15);
    CHECK_EQ(m_v_nx(host, 1), 16);
    CHECK_EQ(m_cv(chost, 1), 27);
    CHECK_EQ(m_cv_nx(chost, 1), 28);

    std::function<int(MemberHost&, int)> m_lref(&MemberHost::lref);
    std::function<int(MemberHost&, int)> m_lref_nx(&MemberHost::lref_nx);
    std::function<int(MemberHost const&, int)> m_clref(&MemberHost::clref);
    std::function<int(MemberHost const&, int)> m_clref_nx(&MemberHost::clref_nx);
    std::function<int(MemberHost volatile&, int)> m_vlref(&MemberHost::vlref);
    std::function<int(MemberHost volatile&, int)> m_vlref_nx(&MemberHost::vlref_nx);
    std::function<int(MemberHost const volatile&, int)> m_cvlref(&MemberHost::cvlref);
    std::function<int(MemberHost const volatile&, int)> m_cvlref_nx(&MemberHost::cvlref_nx);

    CHECK_EQ(m_lref(host, 1), 21);
    CHECK_EQ(m_lref_nx(host, 1), 22);
    CHECK_EQ(m_clref(chost, 1), 33);
    CHECK_EQ(m_clref_nx(chost, 1), 34);
    CHECK_EQ(m_vlref(host, 1), 25);
    CHECK_EQ(m_vlref_nx(host, 1), 26);
    CHECK_EQ(m_cvlref(chost, 1), 37);
    CHECK_EQ(m_cvlref_nx(chost, 1), 38);

    std::function<int(MemberHost&&, int)> m_rref(&MemberHost::rref);
    std::function<int(MemberHost&&, int)> m_rref_nx(&MemberHost::rref_nx);
    std::function<int(MemberHost const&&, int)> m_crref(&MemberHost::crref);
    std::function<int(MemberHost const&&, int)> m_crref_nx(&MemberHost::crref_nx);

    CHECK_EQ(m_rref(MemberHost{10}, 1), 31);
    CHECK_EQ(m_rref_nx(MemberHost{10}, 1), 32);
    CHECK_EQ(m_crref(MemberHost{10}, 1), 33);
    CHECK_EQ(m_crref_nx(MemberHost{10}, 1), 34);

    // Invoking member function pointer via pointer and smart pointer receivers
    std::function<int(MemberHost const*, int)> m_via_ptr(&MemberHost::c_qual);
    std::function<int(std::unique_ptr<MemberHost> const&, int)> m_via_uptr(&MemberHost::c_qual);
    CHECK_EQ(m_via_ptr(&chost, 5), 27);
    CHECK_EQ(m_via_uptr(std::make_unique<MemberHost>(MemberHost{30}), 5), 37);
}

// [func.wrap.func.con] p19-31 Assignment operators and destructor
TEST(function, assignment_operators) {
    int alive = 0, copies = 0, moves = 0;

    {
        std::function<int(int)> f1(TrackedFunctor{10, &alive, &copies, &moves});
        std::function<int(int)> f2(TrackedFunctor{20, &alive, &copies, &moves});
        CHECK_EQ(alive, 2);

        f2 = f1;
        CHECK_EQ(alive, 2);
        CHECK_EQ(f2(1), 11);

        auto& f2_ref = f2;
        f2           = f2_ref;
        CHECK_EQ(alive, 2);
        CHECK_EQ(f2(2), 12);

        std::function<int(int)> empty;
        f2 = empty;
        CHECK_EQ(alive, 1);
        CHECK_FALSE(static_cast<bool>(f2));
    }
    CHECK_EQ(alive, 0);

    {
        std::function<int()> f_good(ThrowingCopyFunctor{100, false});
        std::function<int()> f_bad(ThrowingCopyFunctor{200, true});
        bool caught = false;
        try {
            f_good = f_bad;
        } catch (int e) {
            caught = (e == 42);
        }
        CHECK_TRUE(caught);
        CHECK_TRUE(static_cast<bool>(f_good));
        CHECK_EQ(f_good(), 100);
    }

    {
        std::function<int(int)> f1(TrackedFunctor{30, &alive, &copies, &moves});
        std::function<int(int)> f2(TrackedFunctor{40, &alive, &copies, &moves});

        f2 = std::move(f1);
        CHECK_EQ(alive, 1);
        CHECK_TRUE(static_cast<bool>(f2));
        CHECK_EQ(f2(5), 35);

        auto& f2_ref = f2;
        f2           = std::move(f2_ref);
        CHECK_EQ(alive, 1);
        CHECK_EQ(f2(5), 35);
    }
    CHECK_EQ(alive, 0);

    {
        std::function<int(int)> f(LargeFunctor{77, &alive});
        CHECK_EQ(alive, 1);
        f = nullptr;
        CHECK_EQ(alive, 0);
        CHECK_FALSE(static_cast<bool>(f));
        CHECK_TRUE(f == nullptr);
    }

    {
        CHECK_FALSE((std::is_assignable_v<std::function<int(int)>&, NonCallable>));
        std::function<int(int)> f(LargeFunctor{88, &alive});
        CHECK_EQ(alive, 1);
        f = [](int x) { return x * 3; };
        CHECK_EQ(alive, 0);
        CHECK_EQ(f(4), 12);

        f = static_cast<int (*)(int)>(nullptr);
        CHECK_FALSE(static_cast<bool>(f));
    }

    {
        int state     = 50;
        auto stateful = [&state](int x) {
            state += x;
            return state;
        };
        std::function<int(int)> f;
        CHECK_TRUE(noexcept(f = std::ref(stateful)));
        f = std::ref(stateful);
        CHECK_TRUE(static_cast<bool>(f));
        CHECK_EQ(f(10), 60);
        CHECK_EQ(state, 60);
        CHECK_TRUE(f.target_type() == typeid(std::reference_wrapper<decltype(stateful)>));
    }
}

// [func.wrap.func.mod] & [func.wrap.func.alg] Member and non-member swap
TEST(function, swap_operations) {
    int alive = 0, copies = 0, moves = 0;

    {
        std::function<int(int)> small(TrackedFunctor{5, &alive, &copies, &moves});
        std::function<int(int)> large(LargeFunctor{9, &alive});
        std::function<int(int)> empty;

        int copies_before = copies;

        small.swap(large);
        CHECK_EQ(copies, copies_before);
        CHECK_EQ(alive, 2);
        CHECK_EQ(small(0), 9);
        CHECK_EQ(large(3), 8);

        swap(small, empty);
        CHECK_FALSE(static_cast<bool>(small));
        CHECK_TRUE(static_cast<bool>(empty));
        CHECK_EQ(empty(1), 9);

        empty.swap(empty);
        CHECK_TRUE(static_cast<bool>(empty));
        CHECK_EQ(empty(1), 9);
    }
    CHECK_EQ(alive, 0);
}

// [func.wrap.func.inv] Invocation semantics and bad_function_call
TEST(function, invocation_and_exceptions) {
    std::function<int(int)> empty;
    bool threw_bad_call = false;
    try {
        (void)empty(1);
    } catch (std::bad_function_call const&) {
        threw_bad_call = true;
    } catch (...) {
    }
    CHECK_TRUE(threw_bad_call);

    std::function<void()> void_ret(&free_returns_int);
    void_ret();

    std::function<std::string()> str_ret([]() -> char const* { return "hello"; });
    CHECK_EQ(str_ret(), std::string("hello"));

    std::function<std::size_t(std::string)> consume_str([](std::string s) { return s.size(); });
    std::string input = "abcdef";
    CHECK_EQ(consume_str(input), static_cast<std::size_t>(6));
    CHECK_EQ(input, std::string("abcdef"));
}

// [func.wrap.func.targ] Target access
TEST(function, target_access) {
    std::function<int(int, int)> empty;
    CHECK_TRUE(empty.target_type() == typeid(void));
    CHECK_EQ(empty.target<void>(), static_cast<void*>(nullptr));
    CHECK_EQ(empty.target<int (*)(int, int)>(), static_cast<int (**)(int, int)>(nullptr));

    std::function<int(int, int)> const& cempty = empty;
    CHECK_EQ(cempty.target<void>(), static_cast<void const*>(nullptr));

    std::function<int(int, int)> fp(&free_add);
    CHECK_TRUE(fp.target_type() == typeid(int (*)(int, int)));
    CHECK_EQ(fp.target<void>(), static_cast<void*>(nullptr));
    CHECK_EQ(fp.target<int(int, int)>(), static_cast<int (*)(int, int)>(nullptr));
    CHECK_EQ(fp.target<long (*)(int, int)>(), static_cast<long (**)(int, int)>(nullptr));

    auto** stored_fp = fp.target<int (*)(int, int)>();
    CHECK_NE(stored_fp, static_cast<int (**)(int, int)>(nullptr));
    CHECK_EQ(*stored_fp, &free_add);

    int alive = 0, copies = 0, moves = 0;
    {
        std::function<int(int)> fn(TrackedFunctor{42, &alive, &copies, &moves});
        CHECK_TRUE(fn.target_type() == typeid(TrackedFunctor));

        auto* ptr = fn.target<TrackedFunctor>();
        CHECK_NE(ptr, static_cast<TrackedFunctor*>(nullptr));
        CHECK_EQ(ptr->id, 42);

        ptr->id = 99;
        CHECK_EQ(fn(1), 100);

        std::function<int(int)> const& cfn = fn;
        auto const* cptr                   = cfn.target<TrackedFunctor>();
        CHECK_NE(cptr, static_cast<TrackedFunctor const*>(nullptr));
        CHECK_EQ(cptr->id, 99);

        auto const* cv_ptr = fn.target<TrackedFunctor const>();
        CHECK_NE(cv_ptr, static_cast<TrackedFunctor const*>(nullptr));
        CHECK_EQ(cv_ptr->id, 99);
    }
    CHECK_EQ(alive, 0);
}

TEST_MAIN()