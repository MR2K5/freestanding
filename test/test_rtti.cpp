#include <cstddef>
#include <typeinfo>

#include "tests.hpp"

// Wrapper to map target types to your custom ABI function
template<typename Dst, typename Src> Dst abi_dynamic_cast(Src* src) noexcept {
    return dynamic_cast<Dst>(src);
}

template<typename Dst, typename Src> Dst abi_dynamic_cast_ref(Src& src) {
    return dynamic_cast<Dst>(src);
}

// ============================================================================
// Types Hierarchy Definitions
// ============================================================================

// 1. Single Inheritance
struct Base {
    virtual ~Base() = default;
    int b           = 1;
};
struct Derived1: public Base {
    int d1 = 2;
};
struct Derived2: public Derived1 {
    int d2 = 3;
};

// 2. Multiple Inheritance
struct Left {
    virtual ~Left() = default;
    int l           = 10;
};
struct Middle {
    virtual ~Middle() = default;
    int m             = 20;
};
struct Right {
    virtual ~Right() = default;
    int r            = 30;
};
struct Bottom: public Left, public Middle, public Right {
    int b = 40;
};

// 3. Virtual Inheritance (The Diamond)
struct VBase {
    virtual ~VBase() = default;
    int v            = 100;
};
struct VLeft: virtual public VBase {
    int vl = 200;
};
struct VRight: virtual public VBase {
    int vr = 300;
};
struct VBottom: public VLeft, public VRight {
    int vb = 400;
};

// 4. Repeated Non-Virtual Bases (Ambiguity)
struct RepBase {
    virtual ~RepBase() = default;
    int x              = 1;
};
struct RepLeft: public RepBase {};
struct RepRight: public RepBase {};
struct RepBottom: public RepLeft, public RepRight {};

struct Unrelated {
    virtual ~Unrelated() = default;
};
struct RepUnrelated: public RepBottom, public Unrelated {};

// 5. Access Control & Visibility
struct Target {
    virtual ~Target() = default;
};
struct HiddenTarget: virtual private Target {};
struct PublicTarget: virtual public Target {};
struct VisibilityTest: public HiddenTarget, public PublicTarget {};

struct Source {
    virtual ~Source() = default;
};
struct CrossCastVisibility: public Source, public VisibilityTest {};

// Strict Private/Protected inheritance
struct PrivBase {
    virtual ~PrivBase() = default;
};
struct PrivDerived: private PrivBase {
    PrivBase* get_base_ptr() noexcept { return static_cast<PrivBase*>(this); }
};
struct ProtDerived: protected PrivBase {
    PrivBase* get_base_ptr() noexcept { return static_cast<PrivBase*>(this); }
};

struct PrivSiblingLeft {
    virtual ~PrivSiblingLeft() = default;
};
struct PrivSiblingRight {
    virtual ~PrivSiblingRight() = default;
};
struct PrivComplete: public PrivSiblingLeft, private PrivSiblingRight {};

// 6. Deep Mixed Topology
struct Level1 {
    virtual ~Level1() = default;
    int a             = 1;
};
struct Level2A: public Level1 {};
struct Level2B: public Level1 {};
struct Level3: virtual public Level2A, virtual public Level2B {};
struct Level4: public Level3 {};

// ============================================================================
// 1. Single Inheritance Tests
// ============================================================================

TEST(DynamicCast_SingleInheritance, UpcastAndSelfCast) {
    Derived2 d2;
    Base* b = &d2;

    // Self cast
    CHECK_EQ(abi_dynamic_cast<Base*>(b), b);

    // Upcast via dynamic_cast
    CHECK_EQ(abi_dynamic_cast<Base*>(&d2), b);
}

TEST(DynamicCast_SingleInheritance, DowncastSuccessAndFailure) {
    Derived2 d2;
    Base* b      = &d2;
    Derived1* d1 = &d2;

    // Successful downcasts
    CHECK_EQ(abi_dynamic_cast<Derived2*>(b), &d2);
    CHECK_EQ(abi_dynamic_cast<Derived1*>(b), d1);

    // Failed downcast to deeper sibling/child
    Derived1 actual_d1;
    Base* b_fail = &actual_d1;
    CHECK_EQ(abi_dynamic_cast<Derived2*>(b_fail), nullptr);
}

TEST(DynamicCast_SingleInheritance, NullPointerHandling) {
    Base* null_b = nullptr;
    CHECK_EQ(abi_dynamic_cast<Derived1*>(null_b), nullptr);
    CHECK_EQ(abi_dynamic_cast<Derived2*>(null_b), nullptr);
    CHECK_EQ(abi_dynamic_cast<void*>(null_b), nullptr);
}

// ============================================================================
// 2. Multiple Inheritance & Pointer Adjustments
// ============================================================================

TEST(DynamicCast_MultipleInheritance, SubobjectOffsetsAreNonZero) {
    Bottom b;
    Left* l   = &b;
    Middle* m = &b;
    Right* r  = &b;

    // Ensure our subobjects actually sit at distinct memory addresses
    CHECK_EQ(static_cast<void*>(l), static_cast<void*>(&b));
    CHECK_NE(static_cast<void*>(m), static_cast<void*>(&b));
    CHECK_NE(static_cast<void*>(r), static_cast<void*>(&b));
    CHECK_NE(static_cast<void*>(m), static_cast<void*>(r));
}

TEST(DynamicCast_MultipleInheritance, CrossCastAndDowncastAdjustments) {
    Bottom b;
    Left* l   = &b;
    Middle* m = &b;
    Right* r  = &b;

    // Positive displacement cross-cast
    CHECK_EQ(abi_dynamic_cast<Right*>(l), r);
    CHECK_EQ(abi_dynamic_cast<Middle*>(l), m);

    // Negative displacement cross-cast
    CHECK_EQ(abi_dynamic_cast<Left*>(r), l);
    CHECK_EQ(abi_dynamic_cast<Middle*>(r), m);

    // Downcast from offset subobjects back to complete object
    CHECK_EQ(abi_dynamic_cast<Bottom*>(r), &b);
    CHECK_EQ(abi_dynamic_cast<Bottom*>(m), &b);
}

TEST(DynamicCast_MultipleInheritance, CrossCastFailureOnUnrelatedObject) {
    Middle standalone_m;
    Middle* m = &standalone_m;

    // Cannot cross-cast if complete object does not contain destination
    CHECK_EQ(abi_dynamic_cast<Left*>(m), nullptr);
    CHECK_EQ(abi_dynamic_cast<Right*>(m), nullptr);
    CHECK_EQ(abi_dynamic_cast<Bottom*>(m), nullptr);
}

// ============================================================================
// 3. Virtual Inheritance (Diamond Topology)
// ============================================================================

TEST(DynamicCast_VirtualDiamond, DowncastAndCrossCast) {
    VBottom vb;
    VBase* vbase   = &vb;
    VLeft* vleft   = &vb;
    VRight* vright = &vb;

    // Downcast from shared virtual base to complete object
    CHECK_EQ(abi_dynamic_cast<VBottom*>(vbase), &vb);

    // Cross-cast between virtual branches
    CHECK_EQ(abi_dynamic_cast<VRight*>(vleft), vright);
    CHECK_EQ(abi_dynamic_cast<VLeft*>(vright), vleft);

    // Downcast from virtual base to intermediate branch
    CHECK_EQ(abi_dynamic_cast<VLeft*>(vbase), vleft);
    CHECK_EQ(abi_dynamic_cast<VRight*>(vbase), vright);
}

// ============================================================================
// 4. Ambiguity Resolution
// ============================================================================

TEST(DynamicCast_Ambiguity, UniqueBranchVsAmbiguousDestination) {
    RepBottom rb;
    RepLeft* rl  = &rb;
    RepRight* rr = &rb;

    RepBase* base_left = rl;

    // Downcast from unique branch succeeds
    CHECK_EQ(abi_dynamic_cast<RepLeft*>(base_left), rl);

    // Cross-cast to unique sibling via complete object succeeds
    CHECK_EQ(abi_dynamic_cast<RepRight*>(base_left), rr);

    // Downcast from base_left to complete object succeeds (only one RepBottom contains this
    // subobject)
    CHECK_EQ(abi_dynamic_cast<RepBottom*>(base_left), &rb);

    // Cross-casting to non-unique base fails: RepUnrelated contains two distinct RepBase subobjects
    RepUnrelated ru;
    Unrelated* u = &ru;
    CHECK_EQ(abi_dynamic_cast<RepBase*>(u), nullptr);
}

// ============================================================================
// 5. Access Control & Visibility Rules
// ============================================================================

TEST(DynamicCast_Visibility, PublicPathOverridesHiddenVirtualPath) {
    CrossCastVisibility obj;
    Source* src = &obj;

    // Target is reached via HiddenTarget (private) AND PublicTarget (public).
    // The C++ standard mandates that if any public path exists, it is accessible.
    Target* target = abi_dynamic_cast<Target*>(src);
    CHECK_NE(target, nullptr);
}

TEST(DynamicCast_Visibility, PrivateAndProtectedDowncastFails) {
    PrivDerived priv_obj;
    PrivBase* priv_base = priv_obj.get_base_ptr();

    // Downcasting through private inheritance must be rejected at runtime
    CHECK_EQ(abi_dynamic_cast<PrivDerived*>(priv_base), nullptr);

    ProtDerived prot_obj;
    PrivBase* prot_base = prot_obj.get_base_ptr();

    // Downcasting through protected inheritance must be rejected at runtime
    CHECK_EQ(abi_dynamic_cast<ProtDerived*>(prot_base), nullptr);
}

TEST(DynamicCast_Visibility, SideCastToPrivateSiblingFails) {
    PrivComplete complete;
    PrivSiblingLeft* left = &complete;

    // PrivSiblingRight is private in PrivComplete; cross-cast must fail
    CHECK_EQ(abi_dynamic_cast<PrivSiblingRight*>(left), nullptr);
}

// ============================================================================
// 6. Void Cast (Most-Derived Pointer Lookup)
// ============================================================================

TEST(DynamicCast_VoidCast, ResolvesToHeadOfCompleteObject) {
    Bottom b;
    Left* l   = &b;
    Middle* m = &b;
    Right* r  = &b;

    // From primary base
    CHECK_EQ(abi_dynamic_cast<void*>(l), static_cast<void*>(&b));

    // From offset non-primary bases
    CHECK_EQ(abi_dynamic_cast<void*>(m), static_cast<void*>(&b));
    CHECK_EQ(abi_dynamic_cast<void*>(r), static_cast<void*>(&b));

    // From virtual base
    VBottom vb;
    VBase* vbase = &vb;
    CHECK_EQ(abi_dynamic_cast<void*>(vbase), static_cast<void*>(&vb));
}

// ============================================================================
// 7. Reference Casts & std::bad_cast Handling
// ============================================================================

TEST(DynamicCast_Reference, SuccessfulCastPreservesIdentity) {
    Derived2 d2;
    Base& b = d2;

    Derived2& res = abi_dynamic_cast_ref<Derived2&>(b);
    CHECK_EQ(&res, &d2);
}

TEST(DynamicCast_Reference, FailedCastThrowsBadCast) {
    Derived1 d1;
    Base& b              = d1;
    bool caught_bad_cast = false;

    _TRY {
        // Must throw std::bad_cast because b is not a Derived2
        (void)abi_dynamic_cast_ref<Derived2&>(b);
    }
    _CATCH(std::bad_cast const&) {
        caught_bad_cast = true;
    }
    _CATCHALL {
        caught_bad_cast = false;
    }

    CHECK_EQ(caught_bad_cast, true);
}

// ============================================================================
// 8. Deep Mixed Topology ("The Nightmare Graph")
// ============================================================================

TEST(DynamicCast_DeepMixed, ComplexDagNavigation) {
    Level4 l4;
    Level1* l1_a = static_cast<Level2A*>(&l4);
    Level1* l1_b = static_cast<Level2B*>(&l4);

    // Cross-cast across a virtual junction from one non-virtual top base to another
    CHECK_NE(abi_dynamic_cast<Level2B*>(l1_a), nullptr);
    CHECK_NE(abi_dynamic_cast<Level2A*>(l1_b), nullptr);

    // Downcast from the top of the graph all the way to the root
    CHECK_EQ(abi_dynamic_cast<Level4*>(l1_b), &l4);
    CHECK_EQ(abi_dynamic_cast<Level4*>(l1_a), &l4);
}

// ============================================================================
// Runner Entry Point
// ============================================================================

TEST_MAIN()
