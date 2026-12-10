sdl3_backend_lib = static_library(
	'mocca-backend-sdl3',
	sources: files(
		'SDL3PlatformInterface.cpp',
		'SDL3PlatformSurface.cpp',
	),
	dependencies: [
		dependency('mocca'),
		dependency('sdl3'),
	],
	include_directories: include_directories('.'),
)

sdl3_backend_dep = declare_dependency(
	link_with: sdl3_backend_lib,
	dependencies: [
		dependency('mocca'),
		dependency('sdl3'),
	],
	include_directories: include_directories('.'),
)

meson.override_dependency('mocca-backend-sdl', sdl3_backend_dep)