#pragma once

#include <__autoconfig.hpp>
#include <__platform_config.hpp>

#ifndef __has_feature
#  define __has_feature(x) 0
#endif

#if __has_feature(cxx_rtti)
#  define _STD_HAS_RTTI 1
#else
#  define _STD_HAS_RTTI 0
#endif

#if __has_feature(cxx_exceptions)
#  define _STD_HAS_EH 1
#else
#  define _STD_HAS_EH 0
#endif

#ifdef __cplusplus

void __ignore_all_args(auto&&...) noexcept {}

#  if _STD_HAS_EH
#    define _TRY        try
#    define _CATCH(...) catch (__VA_ARGS__)
#    define _CATCHALL   catch (...)
#    define _THROW(...) throw __VA_ARGS__
#  else
#    define _TRY        if constexpr (true)
#    define _CATCH(...) else if constexpr (false)
#    define _CATCHALL   else if constexpr (false)
#    define _THROW(...) __ignore_all_args(__VA_ARGS__), ::std::terminate()
#  endif

#  define _DELETE_NO_EXCEPTIONS delete ("Building without exception support")

namespace std {
namespace __detail {}
namespace ranges {
namespace __detail {
using namespace ::std::__detail;
}
}  // namespace ranges
}  // namespace std

#  define _STD_RETURN(...)                                                                         \
      noexcept(noexcept(__VA_ARGS__))->decltype(__VA_ARGS__) requires requires { __VA_ARGS__; } {  \
          return __VA_ARGS__;                                                                      \
      }
      #  define _STD_RETURN_REQ(REQ, ...)                                                                         \
      noexcept(noexcept(__VA_ARGS__))->decltype(__VA_ARGS__) requires REQ && requires { __VA_ARGS__; } {  \
          return __VA_ARGS__;                                                                      \
      }


#  include <version>

#endif  // __cplusplus
