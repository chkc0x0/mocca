project(
    'mocca',
    ['cpp', 'c'],
    version: '0.0.1',
    default_options: ['cpp_std=c++23'],
)

sources = [
    'src/core/Application.cpp',
    'src/core/Logger.cpp',
    'src/core/async/Mailbox.cpp',
    'src/core/async/ThreadPool.cpp',
    'src/core/Timer.cpp',
    'src/core/FramePipeline.cpp',
    'src/utils/ThreadGuard.cpp',
    'src/core/Surface.cpp',
    'src/core/Node.cpp',
    'src/core/NodeRef.cpp',
    'src/core/HookStore.cpp',
    'src/core/Context.cpp',
    'src/gfx/Canvas.cpp',
    'src/gfx/TextureRegistry.cpp',
    'src/gfx/RenderTarget.cpp',
    'src/gfx/TextureCache.cpp',
    'src/gfx/ImageDecoderRegistry.cpp',
    'src/gfx/StbImageDecoder.cpp',
    'src/style/StyleApply.cpp',
    'src/style/StylePaintApply.cpp',
    'src/core/Element.cpp',
    'src/a11y/A11y.cpp',
    'src/a11y/Snapshot.cpp',
    'src/core/HookFrame.cpp',
    'src/text/Measure.cpp',
    'src/text/Unicode.cpp',
    'src/core/Identifiers.cpp',
    'src/input/Scroll.cpp',
    'src/style/StyleList.cpp',
    'src/style/StyleSet.cpp',
    'src/style/ComputedStyle.cpp',
    'src/style/StyleStore.cpp',
    'src/anim/Curve.cpp',
    'src/style/StyleValue.cpp',
    'src/text/FontRegistry.cpp',
    'src/text/FontMatcher.cpp',
    'src/text/HarfbuzzUtils.cpp',
    'src/text/TextResolve.cpp',
    'src/text/TextShaper.cpp',
    'src/text/Itemizer.cpp',
    'src/text/FontCoverage.cpp',
    'src/text/ShapeCache.cpp',
    'src/text/TextUtils.cpp',
    'src/text/TextGeometry.cpp',
    'src/text/TextEditor.cpp',
    'src/text/TextKeymap.cpp',
    'src/text/TextLayoutBuilder.cpp',
    'src/text/LayoutCache.cpp',
    'src/text/TextPreflight.cpp',
    'src/text/Bidi.cpp',
    'src/utils/Math.cpp',
    'src/gfx/Capabilities.cpp',
    'src/core/Part.cpp',
    'src/behaviors/State.cpp',
    'src/behaviors/PointerCapture.cpp',
    'src/behaviors/Focus.cpp',
    'src/behaviors/Collection.cpp',
    'src/behaviors/Slot.cpp',
    'src/behaviors/Listbox.cpp',
    'src/behaviors/Selection.cpp',
    'src/behaviors/Motion.cpp',
    'src/behaviors/Placement.cpp',
    'src/behaviors/Popup.cpp',
    'src/gfx/ImageDecoder.cpp',

    'src/widgets/Button.cpp',
    'src/widgets/Hooks.cpp',
    'src/widgets/Switch.cpp',
]

cmake = import('cmake')

cmake_options = cmake.subproject_options()
cmake_options.add_cmake_defines({'WITH_PIC': true})

yoga_dep = cmake.subproject('yoga', options: cmake_options).dependency('yogacore')

dependencies = [
    yoga_dep,
    dependency('harfbuzz'),
    subproject('SheenBidi').get_variable('sheenbidi_dep'),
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

    sources += ['src/utils/TracyAlloc.cpp']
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
    sources += ['src/a11y/AccessKitBridge.cpp']
endif

subdir('tools')

mocca_lib = library(
    'mocca',
    sources: sources,
    dependencies: dependencies,
    include_directories: include_directories('mocca'),
    cpp_pch: 'mocca/core/pch.h',
)

mocca_dep = declare_dependency(
    link_with: mocca_lib,
    dependencies: dependencies,
    include_directories: include_directories('mocca'),
)

if get_option('sandbox')
    executable(
        'sandbox',
        dependencies: [
            mocca_dep,
            dependency('sdl3'),
            subproject('kurva').get_variable('nanovg_dep'),
            dependency('glew'),
        ],
        sources: [
            'sandbox/main.cpp',
            'sandbox/backends/SDL3PlatformSurface.cpp',
            'sandbox/backends/NVGRenderDevice.cpp',
            'sandbox/backends/SDL3PlatformInterface.cpp',
        ],
        include_directories: include_directories('sandbox'),
    )
endif

if get_option('tests')
    test_exe = executable(
        'mocca_tests',
        dependencies: [mocca_dep, dependency('gtest'), dependency('gtest_main')],
        sources: files(
            'test/A11yTest.cpp',
            'test/AnimationTest.cpp',
            'test/ApplicationIdTest.cpp',
            'test/ConcurrencyTest.cpp',
            'test/ContextTest.cpp',
            'test/EventBusTest.cpp',
            'test/EventViewTest.cpp',
            'test/FontTest.cpp',
            'test/FragmentTest.cpp',
            'test/FramePipelineTest.cpp',
            'test/GfxApiTest.cpp',
            'test/HarnessTest.cpp',
            'test/HookTest.cpp',
            'test/LayoutTest.cpp',
            'test/NodeRefTest.cpp',
            'test/PartsTest.cpp',
            'test/RenderTest.cpp',
            'test/StyleCacheTest.cpp',
            'test/StyleStoreTest.cpp',
            'test/SurfaceLifecycleTest.cpp',
            'test/TextLayoutTest.cpp',
            'test/ThreadGuardTest.cpp',
            'test/ThreadSafetyTest.cpp',
            'test/TimerTest.cpp',
            'test/behaviors/CollectionTest.cpp',
            'test/behaviors/ControllableStateTest.cpp',
            'test/behaviors/FocusBehaviorTest.cpp',
            'test/behaviors/ListboxTest.cpp',
            'test/behaviors/PlacementTest.cpp',
            'test/behaviors/PointerCaptureTest.cpp',
            'test/behaviors/PopupTest.cpp',
            'test/behaviors/PrimitiveTest.cpp',
            'test/behaviors/SelectionTest.cpp',
            'test/behaviors/SlotTest.cpp',
            'test/behaviors/TypeaheadTest.cpp',
        ),
        include_directories: include_directories('test'),
        cpp_args: [
            '-Dmc_testFont="@0@"'.format(meson.project_source_root() / 'sandbox' / 'Inter.ttf'),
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
endif
