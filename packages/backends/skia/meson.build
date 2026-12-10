host_os = host_machine.system()

skia_dep = dependency('', required: false)
if host_os == 'windows'
    skia_dep = dependency('skia', fallback: ['skia-windows', 'skia_dep'])
elif host_os == 'linux'
    skia_dep = dependency('skia', fallback: ['skia-linux', 'skia_dep'])
elif host_os == 'darwin'
    skia_dep = dependency('skia', fallback: ['skia-macos', 'skia_dep'])
else
    warning('skia backend: unsupported host, skipping')
    subdir_done()
endif

mocca_skia_lib = static_library(
    'mocca-backend-skia',
    sources: files('src/SkiaRenderDevice.cpp'),
    dependencies: [dependency('mocca'), skia_dep],
    include_directories: include_directories('src', '.'),
)

mocca_skia_dep = declare_dependency(
    link_with: mocca_skia_lib,
    dependencies: [dependency('mocca'), skia_dep],
    include_directories: include_directories('src'),
)

meson.override_dependency('mocca-backend-skia', mocca_skia_dep)
