#include <format>

namespace std {

template struct basic_format_context<std::__fmt_iter_for<char>, char>;
template struct basic_format_parse_context<char>;
template struct __detail::__format_buffer_base<char>;
template struct __detail::__format_buffer_to_string<char>;
template struct __detail::__format_buffer_to_string_n<char>;
template struct __detail::__format_buffer_size<char>;
template struct basic_format_args<format_context>;
template void __do_vformat_runtime(__fmt_iter_for<char>, string_view, format_args);

template struct __std_format_spec<char>;
template void validate_format_spec(
    __std_format_spec<char> const& spec, spec_policy policy, string_view allowed_types = {}
);

}  // namespace std
