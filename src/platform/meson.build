if meson.is_cross_build()
    platform = get_option('platform')
    subdir(platform)
else
    subdir('native')
endif
