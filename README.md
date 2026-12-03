# plainroot-audio-visualizer

`plainroot-audio-visualizer` converts an application's audio snapshot into
normalized visualization levels. It owns no audio capture, device selection,
window system, UI, or renderer. The caller selects an audio source and passes
its spectrum and level snapshot to the visualizer, then draws the resulting
bar values using its rendering stack. The original version 1 API is stateless;
the additive version 2 API optionally smooths levels over time with separate
attack and release constants. The C++ wrapper in
`<plainroot/audio_visualizer/visualizer.hpp>` provides RAII ownership and accepts
output bars as a `std::span`.

The versioned C API is in
`<plainroot/audio_visualizer/visualizer.h>`. It accepts channel-major spectrum
data, combines channels, groups frequency bins into a configurable number of
bars, and applies configurable amplitude compression. Audio level can be used
as a fallback when the raw spectrum peak is at or below the configured
threshold. Processing uses caller-provided storage and does not allocate.
Version 2 smoothing keeps history in the visualizer handle, uses caller-provided
elapsed time, and allocates only when the handle is created or reconfigured.
Calls that process, reset, or reconfigure the same handle must be serialized.

Attack and release are one-pole time constants in seconds; a value of zero
disables smoothing in that direction. The first version 2 frame initializes
the output directly, and later frames advance according to `delta_seconds`.
Version 1 entry points preserve their existing stateless behavior.

## Build and install

```sh
meson setup builddir --prefix=/usr/local
meson compile -C builddir
meson install -C builddir
```

Installation provides `libplainroot-audio-visualizer.so`, the public header,
the `plainroot-audio-visualizer` pkg-config module, and bundled Lua views under
`share/plainroot-audio-visualizer/views`. `bars.lua` is the default view;
`wave.lua` draws a filled waveform from normalized PCM samples. `wave_line.lua`
draws the same samples as a smoothed, rounded line using the batched Lua canvas
polyline primitive. Views may set `bar_count` in their returned table to
request 0 to 1024 spectrum bars from the host. `bars.lua` permits up to 1024 and
`spectrum_waves.lua` requests 256, splitting them across up to four traces
based on the available height. All views use `plainroot-canvas-lua` and accept
host-provided data and theme colors. They derive layout, spacing, stroke
weight, and sample density from `ctx.area`, so the same view can render in
phone, tablet, and laptop-sized areas. Hosts can set `ctx.data.stroke_width`
to a width in logical pixels for Wave Line and Spectrum Waves, including the
baseline during silence. Frequency bars, spectrum traces, and
filled waveform columns pool source samples to match horizontal resolution
while preserving peaks. The waveform line bounds its point density to the
visible area. Meson consumers can use:

```meson
visualizer_dep = dependency('plainroot-audio-visualizer', version: '>= 0.3.0')
```

The library emits visual data, not draw commands. The bundled views are
consumer assets: wallpaperd loads the default bars view or a configured view,
and the standalone test app can switch among all bundled views. The general
toolkit showcase no longer hosts audio capture or visualizer views. Toolkit
Canvas Lua integration is tracked separately in the PlainrootDE Canvas Lua
roadmap in the plainroot-docs repository.

## Standalone test app

The optional `examples/audio-visualizer-test` app exercises source selection,
`plainroot-audio` capture and Cava analysis, and the visualizer API in a focused
toolkit window. In the PlainrootDE workspace, run it with
`just audio-visualizer-test`. The app is a separate consumer and does not add
audio capture or toolkit dependencies to the visualizer library.
Pass `--debug` to the executable to enable `plainroot-core` debug logging for
source discovery and selection, view loads and rendering failures, and periodic
audio level ranges. Records include structured fields for paths, source names,
sample ranges, and emitted draw-command counts. Use `--font PATH` to select a
UI font; a positional font path remains supported.

The transform tests cover validation, channel averaging, uneven bin grouping,
clamping, raw-level fallback, output capacity, and version 2 smoothing. When
`plainroot-canvas-lua` is available, a second test target loads all four shipped
views and checks empty and silent input, narrow and short areas, peak pooling,
maximum requested bar counts, and light/dark theme response. The
`spectrum_waves.lua` palette uses semantic primary, focus, on-surface, and error
roles instead of fixed RGB stops. Waveform mapping and renderer-specific
animation policies remain with consumers.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
