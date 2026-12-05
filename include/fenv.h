#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define FE_DOWNWARD       3
#define FE_TONEAREST      1
#define FE_TOWARDZERO     0
#define FE_TONEAREST_EVEN 1
#define FE_TONEAREST_ODD  4
#define FE_UPWARD         2

// These are not implemented and are mostly just useless noise anyway

// int feclearexcept(int except);
// int fegetexceptflag(fexcept_t* pflag, int except);
// int feraiseexcept(int except);
// int fesetexceptflag(fexcept_t const* pflag, int except);
// int fetestexcept(int except);

[[gnu::nothrow, gnu::always_inline]] inline int fegetround() {
    return __builtin_flt_rounds();
}
[[gnu::nothrow, gnu::always_inline]] inline int fesetround(int mode) {
    auto old = fegetround();
    __builtin_set_flt_rounds(mode);
    return old;
}

// int fegetenv(fenv_t* penv);
// int feholdexcept(fenv_t* penv);
// int fesetenv(fenv_t const* penv);
// int feupdateenv(fenv_t const* penv);

#ifdef __cplusplus
}
#endif
