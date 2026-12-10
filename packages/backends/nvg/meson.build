nvg_backend_lib = static_library(
	'mocca-backend-nvg',
	sources: files(
		'src/NVGRenderDevice.cpp',
	),
	dependencies: [
		dependency('mocca'),
		subproject('kurva').get_variable('nanovg_dep'),
		dependency('glew'),
	],
	include_directories: include_directories('src'),
)

nvg_backend_dep = declare_dependency(
	link_with: nvg_backend_lib,
	dependencies: [
		dependency('mocca'),
		subproject('kurva').get_variable('nanovg_dep'),
		dependency('glew'),
	],
	include_directories: include_directories('src'),
)

meson.override_dependency('mocca-backend-nvg', nvg_backend_dep)
