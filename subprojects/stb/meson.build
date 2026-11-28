project('stb', 'c', version: '0.0.1')

stb_image_lib = static_library(
	'stb_image',
	'stb_image.c',
	override_options: ['optimization=2', 'b_sanitize=none'],
	gnu_symbol_visibility: 'hidden',
)

stb_image_dep = declare_dependency(link_with: stb_image_lib, include_directories: include_directories('.'))