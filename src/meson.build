std_src = files(
    '__cxa_atexit.cpp',
    'cassert.cpp',
    'cstdlib.cpp',
    'cstring.cpp',
    'exception.cpp',
    'new.cpp',
    'format.cpp',
    'common_abi.cpp',
    'crt_init.cpp'
)

if get_option('cpp_rtti')
    std_src += files('rtti.cpp')
endif

host_cpu = host_machine.cpu_family()

std_deps = []
if get_option('has_heap')
    tlsf_dep = tlsf.get_variable('tlsf_dep')
    std_deps += tlsf_dep
endif

extra_objects = []

subdir('arch')
subdir('platform')

std = library(
    'std',
    sources: [std_src, config_h],
    objects: extra_objects,
    include_directories: std_inc,
    dependencies: std_deps,
)

std_dep = declare_dependency(
    link_with: std,
    include_directories: [std_inc],
    dependencies: std_deps,
    sources: config_h,
    compile_args: std_compile_args
)
