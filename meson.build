project(
	'mocca',
	['cpp', 'c'],
	version: '0.0.1',
	meson_version: '>=1.1',
	default_options: ['cpp_std=c++23'],
)

mc_shared = get_option('default_library') != 'static'
if mc_shared
	add_project_arguments('-Dmc_shared', language: 'cpp')
endif

subdir('src')

cmake = import('cmake')

third_party_opts = []
if get_option('optimization') == '0'
	third_party_opts = ['optimization=2']
endif

cmake_options = cmake.subproject_options()
cmake_options.add_cmake_defines({'WITH_PIC': true})
if third_party_opts.length() > 0
	cmake_options.set_override_option('optimization', '2')
endif

yoga_dep = cmake.subproject('yoga', options: cmake_options).dependency('yogacore')

dependencies = [
	yoga_dep,
	dependency('harfbuzz'),
	subproject('SheenBidi', default_options: third_party_opts).get_variable(
		'sheenbidi_dep',
	),
	subproject('stb').get_variable('stb_image_dep'),
	dependency('libunibreak'),
	dependency('libutf8proc'),
	dependency('simdutf'),
	dependency('threads'),
]

if get_option('debug')
	add_project_arguments('-DDEBUG', language: 'cpp')
endif

add_project_arguments(
	'-DMC_VERSION="@0@"'.format(meson.project_version()),
	language: 'cpp',
)

if get_option('tracy')
	add_project_arguments('-DMC_TRACY', language: 'cpp')
	dependencies += dependency(
		'tracy',
		default_options: ['tracy_enable=true', 'on_demand=true'],
	)

	mocca_sources += files('src/utils/TracyAlloc.cpp')
endif

a11y_dep = dependency('', required: false)
if get_option('a11y').enabled()
	a11y_dep = dependency(
		'accesskit-c-0.23',
		required: true,
		fallback: ['accesskit-c', 'accesskit_c_dep'],
	)
	add_project_arguments('-DMC_A11Y_ENABLED=1', language: 'cpp')
endif

dependencies += a11y_dep

if a11y_dep.found()
	mocca_sources += files('src/a11y/AccessKitBridge.cpp')
endif

subdir('tools')

mc_link_args = []
if host_machine.system() == 'windows'
	# REPLACE ME: ideally we'd use mc_api like normal people, but im too lazy to change all the defined stuff now
	mc_link_args += ['-Wl,--export-all-symbols']
endif

mocca_lib = library(
	'mocca',
	sources: mocca_sources,
	dependencies: dependencies,
	include_directories: include_directories('mocca'),
	cpp_pch: 'mocca/core/pch.h',
	cpp_args: mc_shared ? ['-Dmc_building'] : [],
	link_args: mc_link_args,
)

mocca_dep = declare_dependency(
	link_with: mocca_lib,
	dependencies: dependencies,
	include_directories: include_directories('mocca'),
)

meson.override_dependency('mocca', mocca_dep)

subdir('packages')

if get_option('tests')
	subdir('test')
endif
