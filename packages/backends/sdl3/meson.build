sdl3_backend_lib = static_library(
	'mocca-backend-sdl3',
	sources: files(
		'src/SDL3PlatformInterface.cpp',
		'src/SDL3PlatformSurface.cpp',
	),
	dependencies: [
		dependency('mocca'),
		dependency('sdl3'),
		dependency('glew'),
	],
	include_directories: include_directories('src'),
)

sdl3_backend_dep = declare_dependency(
	link_with: sdl3_backend_lib,
	dependencies: [
		dependency('mocca'),
		dependency('sdl3'),
		dependency('glew'),
	],
	include_directories: include_directories('src'),
)

meson.override_dependency('mocca-backend-sdl', sdl3_backend_dep)