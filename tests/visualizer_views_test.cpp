#include <plainroot/canvas_lua/canvas.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <vector>

#ifndef PLAINROOT_AUDIO_VISUALIZER_BARS_VIEW
#error "Meson must provide the bundled Lua view paths"
#endif
#ifndef PLAINROOT_AUDIO_VISUALIZER_WAVE_VIEW
#error "Meson must provide the bundled Lua view paths"
#endif
#ifndef PLAINROOT_AUDIO_VISUALIZER_WAVE_LINE_VIEW
#error "Meson must provide the bundled Lua view paths"
#endif
#ifndef PLAINROOT_AUDIO_VISUALIZER_SPECTRUM_WAVES_VIEW
#error "Meson must provide the bundled Lua view paths"
#endif

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,             \
                   #condition);                                                \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

struct ViewDeleter {
  void operator()(plainroot_canvas_lua_view *view) const {
    plainroot_canvas_lua_view_destroy(view);
  }
};
using View = std::unique_ptr<plainroot_canvas_lua_view, ViewDeleter>;

struct CommandsDeleter {
  void operator()(plainroot_render_command_list_v2 *commands) const {
    plainroot_render_command_list_v2_destroy(commands);
  }
};
using Commands =
    std::unique_ptr<plainroot_render_command_list_v2, CommandsDeleter>;

struct Color {
  std::array<float, 4> rgba{};
};

struct RenderResult {
  plainroot_canvas_lua_result_v1 status =
      PLAINROOT_CANVAS_LUA_RESULT_INVALID_ARGUMENT;
  size_t command_count = 0;
  std::vector<uint32_t> command_types;
  std::vector<Color> colors;
  std::vector<float> heights;
  std::vector<float> polyline_y;
};

plainroot_canvas_lua_theme_v1 make_theme(bool dark) {
  plainroot_canvas_lua_theme_v1 theme{};
  theme.struct_size = sizeof(theme);
  if (dark)
    theme.flags = PLAINROOT_CANVAS_LUA_THEME_DARK;

  const std::array<std::array<float, 4>, 9> colors =
      dark
          ? std::array<std::array<float, 4>, 9>{{{{0.055F, 0.060F, 0.080F,
                                                   1.0F}},
                                                 {{0.055F, 0.060F, 0.080F,
                                                   1.0F}},
                                                 {{0.12F, 0.13F, 0.16F, 1.0F}},
                                                 {{0.93F, 0.93F, 0.96F, 1.0F}},
                                                 {{0.76F, 0.77F, 0.81F, 1.0F}},
                                                 {{0.70F, 0.80F, 1.00F, 1.0F}},
                                                 {{0.10F, 0.13F, 0.20F, 1.0F}},
                                                 {{0.55F, 0.90F, 0.70F, 1.0F}},
                                                 {{1.00F, 0.68F, 0.64F, 1.0F}}}}
          : std::array<std::array<float, 4>, 9>{
                {{{1.00F, 1.00F, 1.00F, 1.0F}},
                 {{1.00F, 1.00F, 1.00F, 1.0F}},
                 {{0.93F, 0.94F, 0.97F, 1.0F}},
                 {{0.10F, 0.11F, 0.14F, 1.0F}},
                 {{0.30F, 0.32F, 0.36F, 1.0F}},
                 {{0.20F, 0.30F, 0.65F, 1.0F}},
                 {{1.00F, 1.00F, 1.00F, 1.0F}},
                 {{0.13F, 0.38F, 0.24F, 1.0F}},
                 {{0.70F, 0.05F, 0.09F, 1.0F}}}};
  for (size_t role = 0; role < colors.size(); ++role)
    std::copy(colors[role].begin(), colors[role].end(), theme.colors[role]);
  return theme;
}

View load_view(const char *path, uint32_t expected_bar_count) {
  plainroot_canvas_lua_options_v1 options{};
  CHECK(plainroot_canvas_lua_options_default_v1(&options) ==
        PLAINROOT_CANVAS_LUA_RESULT_OK);
  View view(plainroot_canvas_lua_view_create_v1(&options));
  CHECK(view != nullptr);
  if (view == nullptr)
    return view;

  char error[512]{};
  CHECK(plainroot_canvas_lua_view_load_v1(view.get(), path, error,
                                          sizeof(error)) ==
        PLAINROOT_CANVAS_LUA_RESULT_OK);
  uint32_t bar_count = UINT32_MAX;
  CHECK(plainroot_canvas_lua_view_get_bar_count_v1(view.get(), &bar_count) ==
        PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(bar_count == expected_bar_count);
  return view;
}

RenderResult render(plainroot_canvas_lua_view *view, float width, float height,
                    const std::vector<double> &bars,
                    const std::vector<double> &waveform,
                    const plainroot_canvas_lua_theme_v1 &theme) {
  RenderResult result;
  Commands commands(plainroot_render_command_list_v2_create());
  CHECK(commands != nullptr);
  if (commands == nullptr)
    return result;

  std::vector<plainroot_canvas_lua_value_v1> bar_values(bars.size());
  std::vector<plainroot_canvas_lua_value_v1> wave_values(waveform.size());
  for (size_t i = 0; i < bars.size(); ++i) {
    bar_values[i].struct_size = sizeof(bar_values[i]);
    bar_values[i].type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
    bar_values[i].number_value = bars[i];
  }
  for (size_t i = 0; i < waveform.size(); ++i) {
    wave_values[i].struct_size = sizeof(wave_values[i]);
    wave_values[i].type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
    wave_values[i].number_value = waveform[i];
  }

  static constexpr char bars_name[] = "bars";
  static constexpr char waveform_name[] = "waveform";
  std::array<plainroot_canvas_lua_value_v1, 2> data{};
  data[0].struct_size = sizeof(data[0]);
  data[0].type = PLAINROOT_CANVAS_LUA_VALUE_ARRAY;
  data[0].name = bars_name;
  data[0].name_length = sizeof(bars_name) - 1;
  data[0].children = bar_values.data();
  data[0].child_count = static_cast<uint32_t>(bar_values.size());
  data[1].struct_size = sizeof(data[1]);
  data[1].type = PLAINROOT_CANVAS_LUA_VALUE_ARRAY;
  data[1].name = waveform_name;
  data[1].name_length = sizeof(waveform_name) - 1;
  data[1].children = wave_values.data();
  data[1].child_count = static_cast<uint32_t>(wave_values.size());

  plainroot_canvas_lua_context_v1 context{};
  context.struct_size = sizeof(context);
  context.area = {sizeof(context.area), 0.0F, 0.0F, width, height, 1.0F};
  context.theme = theme;
  context.time_seconds = 1.25;
  context.delta_seconds = 1.0 / 60.0;
  context.frame_index = 7;
  context.data = data.data();
  context.data_count = static_cast<uint32_t>(data.size());

  char error[512]{};
  const auto render_status = plainroot_canvas_lua_view_render_v1(
      view, &context, commands.get(), error, sizeof(error));
  result.status = render_status;
  if (render_status != PLAINROOT_CANVAS_LUA_RESULT_OK && width > 0.0F &&
      height > 0.0F) {
    std::fprintf(stderr, "Canvas view render failed: %s\n", error);
    CHECK(false);
  }
  result.command_count = plainroot_render_command_list_v2_count(commands.get());
  for (size_t i = 0; i < result.command_count; ++i) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    CHECK(plainroot_render_command_list_v2_get(commands.get(), i, &command));
    result.command_types.push_back(command.base.type);
    result.heights.push_back(command.base.height);
    if (command.base.type == PLAINROOT_RENDER_COMMAND_POLYLINE &&
        command.base.spectrum != nullptr) {
      for (uint32_t point = 0; point < command.base.bar_count; ++point) {
        const size_t offset = static_cast<size_t>(point) * 6;
        result.polyline_y.push_back(
            static_cast<float>(command.base.spectrum[offset + 1]));
        result.colors.push_back({{
            static_cast<float>(command.base.spectrum[offset + 2]),
            static_cast<float>(command.base.spectrum[offset + 3]),
            static_cast<float>(command.base.spectrum[offset + 4]),
            static_cast<float>(command.base.spectrum[offset + 5]),
        }});
      }
    } else {
      result.colors.push_back({{
          command.base.color[0],
          command.base.color[1],
          command.base.color[2],
          command.base.color[3],
      }});
    }
  }
  return result;
}

double linearize(float channel) {
  return channel <= 0.04045F ? channel / 12.92
                             : std::pow((channel + 0.055) / 1.055, 2.4);
}

double contrast(const Color &foreground, const float background[4]) {
  const double fg_luminance = 0.2126 * linearize(foreground.rgba[0]) +
                              0.7152 * linearize(foreground.rgba[1]) +
                              0.0722 * linearize(foreground.rgba[2]);
  const double bg_luminance = 0.2126 * linearize(background[0]) +
                              0.7152 * linearize(background[1]) +
                              0.0722 * linearize(background[2]);
  return (std::max(fg_luminance, bg_luminance) + 0.05) /
         (std::min(fg_luminance, bg_luminance) + 0.05);
}

void check_visible_contrast(const RenderResult &rendered,
                            const plainroot_canvas_lua_theme_v1 &theme) {
  CHECK(!rendered.colors.empty());
  for (const auto &color : rendered.colors) {
    CHECK(color.rgba[3] > 0.99F);
    CHECK(contrast(color, theme.colors[1]) >= 3.0);
  }
}

void test_view(const char *path, uint32_t expected_bar_count,
               bool expects_spectrum) {
  auto view = load_view(path, expected_bar_count);
  if (view == nullptr)
    return;

  const auto light = make_theme(false);
  const auto dark = make_theme(true);
  const std::vector<double> empty;
  const std::vector<double> silence(256, 0.0);
  std::vector<double> bars(256, 0.0);
  std::vector<double> waveform(256, 0.0);
  bars[37] = 0.95;
  waveform[37] = 0.95;
  waveform[151] = -0.65;

  const auto no_data = render(view.get(), 320.0F, 160.0F, empty, empty, light);
  CHECK(no_data.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(no_data.command_count == 0);

  const auto zero_size =
      render(view.get(), 0.0F, 160.0F, bars, waveform, light);
  CHECK(zero_size.status == PLAINROOT_CANVAS_LUA_RESULT_INVALID_ARGUMENT);

  const auto zero_area = render(view.get(), 1.0F, 1.0F, bars, waveform, light);
  CHECK(zero_area.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(zero_area.command_count > 0);

  const auto silent =
      render(view.get(), 320.0F, 160.0F, silence, silence, light);
  CHECK(silent.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(silent.command_count > 0);

  const auto small = render(view.get(), 3.0F, 2.0F, bars, waveform, light);
  CHECK(small.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(small.command_count > 0);

  const auto short_area =
      render(view.get(), 180.0F, 28.0F, bars, waveform, light);
  CHECK(short_area.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(short_area.command_count > 0);

  const auto large = render(view.get(), 6000.0F, 320.0F, bars, waveform, light);
  CHECK(large.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(large.command_count > 0);
  CHECK(large.command_count <= 2048);
  if (expects_spectrum) {
    CHECK(std::all_of(large.command_types.begin(), large.command_types.end(),
                      [](uint32_t type) {
                        return type == PLAINROOT_RENDER_COMMAND_POLYLINE;
                      }));
  }

  const auto themed_light =
      render(view.get(), 320.0F, 160.0F, bars, waveform, light);
  const auto themed_dark =
      render(view.get(), 320.0F, 160.0F, bars, waveform, dark);
  check_visible_contrast(themed_light, light);
  check_visible_contrast(themed_dark, dark);
  CHECK(!themed_light.colors.empty() && !themed_dark.colors.empty());
  if (!themed_light.colors.empty() && !themed_dark.colors.empty())
    CHECK(themed_light.colors[0].rgba != themed_dark.colors[0].rgba);
}

void test_bars_peak_pooling_and_maximum_count() {
  auto view = load_view(PLAINROOT_AUDIO_VISUALIZER_BARS_VIEW, 1024);
  if (view == nullptr)
    return;

  const auto theme = make_theme(false);
  std::vector<double> bars(128, 0.0);
  bars[39] = 1.0;
  const std::vector<double> empty;
  const auto pooled = render(view.get(), 20.0F, 200.0F, bars, empty, theme);
  CHECK(pooled.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(pooled.command_count == 4);
  CHECK(pooled.heights.size() == 4);
  if (pooled.heights.size() == 4)
    CHECK(pooled.heights[1] > 100.0F);

  std::vector<double> maximum(1024, 0.5);
  const auto full_resolution =
      render(view.get(), 6000.0F, 300.0F, maximum, empty, theme);
  CHECK(full_resolution.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(full_resolution.command_count == 1024);
}

void test_spectrum_wave_peak_pooling() {
  auto view = load_view(PLAINROOT_AUDIO_VISUALIZER_SPECTRUM_WAVES_VIEW, 256);
  if (view == nullptr)
    return;

  std::vector<double> bars(256, 0.0);
  bars[20] = 1.0;
  const std::vector<double> empty;
  const auto rendered =
      render(view.get(), 256.0F, 320.0F, bars, empty, make_theme(false));
  CHECK(rendered.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(rendered.command_count == 4);
  CHECK(!rendered.polyline_y.empty());
  if (!rendered.polyline_y.empty())
    CHECK(*std::min_element(rendered.polyline_y.begin(),
                            rendered.polyline_y.end()) < 40.0F);

  const auto single_sample =
      render(view.get(), 256.0F, 320.0F, {1.0}, empty, make_theme(false));
  CHECK(single_sample.status == PLAINROOT_CANVAS_LUA_RESULT_OK);
  CHECK(single_sample.command_count == 0);
}

} // namespace

int main() {
  test_view(PLAINROOT_AUDIO_VISUALIZER_BARS_VIEW, 1024, false);
  test_view(PLAINROOT_AUDIO_VISUALIZER_WAVE_VIEW, 0, false);
  test_view(PLAINROOT_AUDIO_VISUALIZER_WAVE_LINE_VIEW, 0, false);
  test_view(PLAINROOT_AUDIO_VISUALIZER_SPECTRUM_WAVES_VIEW, 256, true);
  test_bars_peak_pooling_and_maximum_count();
  test_spectrum_wave_peak_pooling();
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
