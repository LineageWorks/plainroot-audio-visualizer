# lattice-audio-visualizer

`lattice-audio-visualizer` converts an application's audio snapshot into
normalized visualization levels. It owns no audio capture, device selection,
window system, UI, or renderer. The caller selects an audio source and passes
its spectrum and level snapshot to the visualizer, then draws the resulting
bar values using its rendering stack. The C++ wrapper in
`<lattice/audio_visualizer/visualizer.hpp>` provides RAII ownership and accepts
output bars as a `std::span`.

The versioned C API is in
`<lattice/audio_visualizer/visualizer.h>`. It accepts channel-major spectrum
data, combines channels, groups frequency bins into a configurable number of
bars, and applies configurable amplitude compression. Audio level can be used
as a fallback when the spectrum is silent. Processing uses caller-provided
storage and does not allocate.

## Build and install

```sh
meson setup builddir --prefix=/usr/local
meson compile -C builddir
meson install -C builddir
```

Installation provides `liblattice-audio-visualizer.so`, the public header,
and a `lattice-audio-visualizer` pkg-config module. Meson consumers can use:

```meson
visualizer_dep = dependency('lattice-audio-visualizer', version: '>= 0.1.0')
```

The library emits visual data, not draw commands. Wallpaperd, UI adapters, and
other consumers can render the same levels as bars, curves, particles, or
other project-specific effects.

## Standalone test app

The optional `examples/audio-visualizer-test` app exercises source selection,
PipeWire capture, Cava spectrum analysis, and the visualizer API in a focused
toolkit window. In the LatticeDesktop workspace, run it with
`just audio-visualizer-test`. The app is a separate consumer and does not add
audio capture or toolkit dependencies to the visualizer library.

This first version is stateless between frames. Temporal smoothing, waveform
mapping, and animated rendering policies can be added when multiple consumers
need the same behavior.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
