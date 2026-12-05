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

if get_option('enable_tests') == false
    subdir_done()
endif

host_ld = files('host.ld')

test_dep = declare_dependency(
    dependencies: std_dep,
    link_args: '-Wl,-T' + host_ld[0].full_path(),
    sources: files('../src/x64-crt0.cpp'),
)

test_cases = [
    'test_string',
    'test_optional',
    'test_vector',
    'test_uninit_algo',
    'test_variant',
    'test_any',
    'test_cstring',
    'test_simd',
    'test_unique_ptr',
    'test_function',
]

if get_option('cpp_rtti')
    test_cases += 'test_rtti'
endif

if get_option('cpp_eh') == 'default'
    test_cases += 'test_exception'
endif

foreach t : test_cases
    elf = executable(
        t,
        sources: files(t + '.cpp'),
        dependencies: test_dep,
        link_depends: host_ld,
    )

    test(t, elf, protocol: 'gtest')
endforeach
