test_exe = executable(
	'mocca_tests',
	dependencies: [mocca_dep, dependency('gtest'), dependency('gtest_main')],
	sources: files(
		'A11yTest.cpp',
		'AnimationTest.cpp',
		'ApplicationIdTest.cpp',
		'ComponentTest.cpp',
		'ConcurrencyTest.cpp',
		'ContextTest.cpp',
		'EventBusTest.cpp',
		'EventViewTest.cpp',
		'FontTest.cpp',
		'FragmentTest.cpp',
		'FramePipelineTest.cpp',
		'GfxApiTest.cpp',
		'HarnessTest.cpp',
		'HookTest.cpp',
		'LayoutTest.cpp',
		'ScrollAreaTest.cpp',
		'NodeRefTest.cpp',
		'PartsTest.cpp',
		'RenderTest.cpp',
		'SelectorTest.cpp',
		'StyleSheetTest.cpp',
		'StyleCacheTest.cpp',
		'StyleStoreTest.cpp',
		'SurfaceLifecycleTest.cpp',
		'TextLayoutTest.cpp',
		'ThreadGuardTest.cpp',
		'ThreadSafetyTest.cpp',
		'TimerTest.cpp',
		'ZombieTest.cpp',
		'behaviors/CollectionTest.cpp',
		'behaviors/ControllableStateTest.cpp',
		'behaviors/FocusBehaviorTest.cpp',
		'behaviors/ListboxTest.cpp',
		'behaviors/PlacementTest.cpp',
		'behaviors/PointerCaptureTest.cpp',
		'behaviors/PopupTest.cpp',
		'behaviors/PrimitiveTest.cpp',
		'behaviors/SelectionTest.cpp',
		'behaviors/SlotTest.cpp',
		'behaviors/TypeaheadTest.cpp',
	),
	include_directories: include_directories('.'),
	cpp_args: [
		'-Dmc_testFont="@0@"'.format(meson.project_source_root() / 'packages' / 'sandbox' / 'Inter.ttf'),
	],
	override_options: ['unity=on', 'unity_size=8'],
)

tsan_env = []
if 'thread' in get_option('b_sanitize')
	tsan_env += [
		'TSAN_OPTIONS=suppressions='
		+ (meson.project_source_root() / 'assets' / 'tsan.supp'),
	]
endif

test(
	'mocca',
	test_exe,
	timeout: 300,
	env: tsan_env,
)
