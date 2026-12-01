project(
  'plainroot-audio-visualizer-test',
  'cpp',
  version: '0.1.0',
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
  ],
)

subdir('po')

toolkit_dep = dependency('plainroot-toolkit', version: '>= 0.7.0')
core_dep = dependency('plainroot-core', version: '>= 0.3.0')
ui_dep = dependency('plainroot-ui', version: '>= 0.6.0')
render_dep = dependency('plainroot-render', version: '>= 0.8.0')
visualizer_dep = dependency('plainroot-audio-visualizer', version: '>= 0.1.0')
audio_dep = dependency('plainroot-audio', version: '>= 0.1.0')
i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
canvas_lua_dep = dependency('plainroot-canvas-lua', version: '>= 0.2.0')
threads_dep = dependency('threads')

executable(
  'plainroot-audio-visualizer-test',
  [
    'main.cpp',
    'audio_source_monitor.cpp',
    'audio_spectrum_processor.cpp',
    'lua_bars_view.cpp',
  ],
  cpp_args: ['-DAUDIO_VISUALIZER_BARS_LUA_PATH="' +
             (meson.current_source_dir() / '../../views/bars.lua') + '"',
             '-DAUDIO_VISUALIZER_WAVE_LUA_PATH="' +
             (meson.current_source_dir() / '../../views/wave.lua') + '"',
             '-DAUDIO_VISUALIZER_WAVE_LINE_LUA_PATH="' +
             (meson.current_source_dir() / '../../views/wave_line.lua') + '"',
             '-DAUDIO_VISUALIZER_SPECTRUM_WAVES_LUA_PATH="' +
             (meson.current_source_dir() / '../../views/spectrum_waves.lua') + '"'],
  dependencies: [toolkit_dep, core_dep, ui_dep, visualizer_dep, canvas_lua_dep,
                 audio_dep, i18n_dep, threads_dep],
  install: false,
)

audio_health_tests = executable(
  'plainroot-audio-health-tests',
  'audio_health_test.cpp',
  install: false,
  build_by_default: get_option('build_tests'),
)
test('Audio visualizer capture health', audio_health_tests)

audio_spectrum_processor_tests = executable(
  'plainroot-audio-spectrum-processor-tests',
  ['audio_spectrum_processor_test.cpp', 'audio_spectrum_processor.cpp'],
  dependencies: [toolkit_dep, visualizer_dep],
  install: false,
  build_by_default: get_option('build_tests'),
)
test('Audio spectrum processor cadence', audio_spectrum_processor_tests)

lua_bars_view_theme_tests = executable(
  'plainroot-audio-visualizer-lua-theme-tests',
  ['tests/lua_bars_view_theme_test.cpp', 'lua_bars_view.cpp'],
  cpp_args: ['-DPLAINROOT_AUDIO_VISUALIZER_THEME_FIXTURE="' +
             (meson.current_source_dir() / 'tests/lua_bars_view_theme.lua') + '"'],
  dependencies: [core_dep, ui_dep, render_dep, canvas_lua_dep],
  install: false,
  build_by_default: get_option('build_tests'),
)
test('Lua visualizer view follows UI theme', lua_bars_view_theme_tests)
