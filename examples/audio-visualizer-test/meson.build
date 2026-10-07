project(
  'lattice-audio-visualizer-test',
  'cpp',
  version: '0.1.0',
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
  ],
)

toolkit_dep = dependency('lattice-toolkit', version: '>= 0.2.0')
ui_dep = dependency('lattice-ui', version: '>= 0.5.0')
visualizer_dep = dependency('lattice-audio-visualizer', version: '>= 0.1.0')
threads_dep = dependency('threads')
pipewire_dep = dependency('libpipewire-0.3', version: '>= 0.3')
cava_dep = dependency('cava', version: '>= 0.10.6')

executable(
  'lattice-audio-visualizer-test',
  [
    'main.cpp',
    'audio_source_monitor.cpp',
    'audio_spectrum_processor.cpp',
  ],
  dependencies: [toolkit_dep, ui_dep, visualizer_dep, threads_dep,
                 pipewire_dep, cava_dep],
  install: false,
)
