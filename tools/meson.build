embed = executable(
	'embed',
	sources: 'embed.c',
	override_options: [
		'optimization=3',
		'debug=false',
		'b_ndebug=true',
	],
)

embedded_font = custom_target(
	'embedded-font',
	input: '../assets/fonts/inter-subset.ttf',
	output: 'EmbeddedFont.cpp',
	command: [
		embed,
		'@INPUT@',
		'@OUTPUT@',
		'embeddedInterFont',
		'mocca::mtext::detail',
	],
)

mocca_sources += embedded_font

svg2font = executable(
	'svg2font',
	sources: 'svg2font.c',
	override_options: [
		'optimization=3',
		'debug=false',
		'b_ndebug=true',
	],
)
