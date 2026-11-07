if host_cpu != 'arm'
    std_src += files('cxa_guard.cpp')

    if get_option('cpp_eh') == 'default'
        std_src += files('eh1.cpp', 'eh2.cpp')
    endif
endif
