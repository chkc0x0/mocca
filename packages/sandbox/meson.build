mono_font = custom_target(
	'sandbox-mono-font',
	input: 'JetBrainsMono.ttf',
	output: 'EmbeddedFont.cpp',
	command: [
		embed,
		'@INPUT@',
		'@OUTPUT@',
		'jetBrainsMonoFont',
		'sandbox::detail',
	],
)

executable(
	'sandbox',
	sources: ['main.cpp', mono_font],
	dependencies: [
		dependency('mocca'),
		dependency('mocca-backend-sdl'),
		dependency('mocca-backend-skia'),
	],
	include_directories: include_directories('.'),
)
