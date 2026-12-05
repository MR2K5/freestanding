
if meson.is_cross_build()
    platform = get_option('platform')
else
    platform = 'hosted'
endif

subdir(platform)
platform_hdr_src = files(meson.current_source_dir() / platform / '__platform_config.hpp')
