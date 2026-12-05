#pragma once

// #include <__memory/allocator.hpp>
#include <__string/char_traits.hpp>

namespace std {
    
template<class T> class allocator;
template<class Ch, class Tr = char_traits<Ch>, class Allocator = allocator<Ch>> class basic_string;
template<class Ch, class Tr = char_traits<Ch>> class basic_string_view;

using string    = basic_string<char>;
using u8string  = basic_string<char8_t>;
using u16string = basic_string<char16_t>;
using u32string = basic_string<char32_t>;
using wstring   = basic_string<wchar_t>;

using string_view    = basic_string_view<char>;
using u8string_view  = basic_string_view<char8_t>;
using u16string_view = basic_string_view<char16_t>;
using u32string_view = basic_string_view<char32_t>;
using wstring_view   = basic_string_view<wchar_t>;

}  // namespace std
