executable(
	'sandbox',
	sources: 'main.cpp',
	dependencies: [
		dependency('mocca'),
		dependency('mocca-backend-sdl'),
		dependency('mocca-backend-skia'),
	],
	include_directories: include_directories('.'),
	cpp_args: [
		'-DMC_SANDBOX_FONT="@0@"'.format(meson.current_source_dir() / 'Inter.ttf'),
	],
)
