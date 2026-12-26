test_exe = executable(
	'mocca_tests',
	dependencies: [mocca_dep, dependency('gtest'), dependency('gtest_main')],
	sources: files(
		'behaviors/CaretBlinkTest.cpp',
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
		'widgets/InputBaseTest.cpp',
		'widgets/ScrollAreaTest.cpp',
		'A11yTest.cpp',
		'AnimationTest.cpp',
		'ApplicationIdTest.cpp',
		'ComponentRegistryTest.cpp',
		'ComponentTest.cpp',
		'ConcurrencyTest.cpp',
		'ContextTest.cpp',
		'EventBusTest.cpp',
		'EventViewTest.cpp',
		'FlipTest.cpp',
		'FontTest.cpp',
		'FragmentTest.cpp',
		'FramePipelineTest.cpp',
		'GestureTest.cpp',
		'GfxApiTest.cpp',
		'HarnessTest.cpp',
		'HookTest.cpp',
		'LayoutTest.cpp',
		'NodeRefTest.cpp',
		'PartsTest.cpp',
		'PathDataTest.cpp',
		'PathRenderTest.cpp',
		'PathStyleTest.cpp',
		'RenderTest.cpp',
		'ScrollExtentTest.cpp',
		'SelectorTest.cpp',
		'StyleCacheTest.cpp',
		'StyleSheetTest.cpp',
		'StyleSheetScopeTest.cpp',
		'StyleStoreTest.cpp',
		'SurfaceLifecycleTest.cpp',
		'EditableParityTest.cpp',
		'TextInputPolicyTest.cpp',
		'TextKeymapTest.cpp',
		'TextEditorTest.cpp',
		'TextLayoutTest.cpp',
		'ThreadGuardTest.cpp',
		'ThreadSafetyTest.cpp',
		'TimerTest.cpp',
		'UnitsTest.cpp',
		'ValueTest.cpp',
		'ZombieTest.cpp',
	),
	include_directories: include_directories('.'),
	cpp_args: [
		'-Dmc_editableGolden="'
		+ (meson.project_source_root() / 'test' / 'data' / 'input-golden.tsv')
		+ '"',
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
