embed = executable('embed', sources: 'embed.c')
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

sources += embedded_font
