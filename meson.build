project(
  'plainroot-audio-visualizer',
  'cpp',
  version: '0.2.0',
  license: 'LGPL-3.0-or-later',
  license_files: ['LICENSE', 'COPYING'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

visualizer_library = library(
  'plainroot-audio-visualizer',
  'src/visualizer.cpp',
  include_directories: include_directories('include'),
  cpp_args: ['-DPLAINROOT_AUDIO_VISUALIZER_BUILD', '-fvisibility-inlines-hidden'],
  version: meson.project_version(),
  soversion: '0',
  gnu_symbol_visibility: 'hidden',
  install: true,
)

visualizer_tests = executable(
  'plainroot-audio-visualizer-tests',
  'tests/visualizer_test.cpp',
  dependencies: declare_dependency(
    link_with: visualizer_library,
    include_directories: include_directories('include'),
  ),
  build_by_default: get_option('build_tests'),
)
test('Audio visualizer transform', visualizer_tests)

canvas_lua_dep = dependency('plainroot-canvas-lua', version: '>= 0.2.0',
                            required: false)
if canvas_lua_dep.found()
  visualizer_view_tests = executable(
    'plainroot-audio-visualizer-view-tests',
    'tests/visualizer_views_test.cpp',
    dependencies: canvas_lua_dep,
    cpp_args: [
      '-DPLAINROOT_AUDIO_VISUALIZER_BARS_VIEW="' +
        (meson.current_source_dir() / 'views/bars.lua') + '"',
      '-DPLAINROOT_AUDIO_VISUALIZER_WAVE_VIEW="' +
        (meson.current_source_dir() / 'views/wave.lua') + '"',
      '-DPLAINROOT_AUDIO_VISUALIZER_WAVE_LINE_VIEW="' +
        (meson.current_source_dir() / 'views/wave_line.lua') + '"',
      '-DPLAINROOT_AUDIO_VISUALIZER_SPECTRUM_WAVES_VIEW="' +
        (meson.current_source_dir() / 'views/spectrum_waves.lua') + '"',
    ],
    install: false,
    build_by_default: get_option('build_tests'),
  )
  test('Audio visualizer Lua views', visualizer_view_tests)
endif

install_headers(
  'include/plainroot/audio_visualizer/visualizer.h',
  'include/plainroot/audio_visualizer/visualizer.hpp',
  subdir: 'plainroot/audio_visualizer',
)

install_data('views/bars.lua',
  install_dir: get_option('datadir') / 'plainroot-audio-visualizer' / 'views')
install_data('views/wave.lua',
  install_dir: get_option('datadir') / 'plainroot-audio-visualizer' / 'views')
install_data('views/wave_line.lua',
  install_dir: get_option('datadir') / 'plainroot-audio-visualizer' / 'views')
install_data('views/spectrum_waves.lua',
  install_dir: get_option('datadir') / 'plainroot-audio-visualizer' / 'views')

pkg = import('pkgconfig')
pkg.generate(
  visualizer_library,
  name: 'plainroot-audio-visualizer',
  description: 'Renderer-neutral audio visualization data for PlainrootDE',
  version: meson.project_version(),
  subdirs: '.',
)
