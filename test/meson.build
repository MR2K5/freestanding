# if meson.is_cross_build()
#     if host_cpu == 'arm' and get_option('platform') == 'semihosting'
#         qemu = find_program('qemu-system-arm')
#         add_test_setup(
#             'qemu_system',
#             exe_wrapper: [
#                 qemu,
#                 '-M lm3s6965evb',
#                 '-cpu cortex-m4',
#                 '-nographic',
#                 '-semihosting',
#                 '-kernel',
#             ],
#             is_default: true,
#         )
#     else
#         error('no test setup defined for this architecture')
#     endif
# endif

# if get_option('cpp_rtti') == true
#     test_rtti = executable(
#         'test-rtti',
#         sources: files('test_rtti.cpp'),
#         dependencies: [std_dep],
#         cpp_args: '-frtti',
#     )

#     test('rtti', test_rtti)
# endif

test_string = executable('test-string', sources: 'test_string.cpp', dependencies: std_dep)
test('string', test_string)
