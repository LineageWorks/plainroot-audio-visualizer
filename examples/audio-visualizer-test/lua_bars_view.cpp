#include "lua_bars_view.hpp"

#include <plainroot/core/log.hpp>
#include <plainroot/ui/ui.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace visualizer_test {
namespace {

plainroot_log_field_v1 string_field(const char* key, const char* value) {
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = PLAINROOT_LOG_VALUE_STRING;
  field.value.string_value = value;
  return field;
}

plainroot_log_field_v1 uint64_field(const char* key, uint64_t value) {
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = PLAINROOT_LOG_VALUE_UINT64;
  field.value.uint64_value = value;
  return field;
}

plainroot_log_field_v1 double_field(const char* key, double value) {
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = PLAINROOT_LOG_VALUE_DOUBLE;
  field.value.double_value = value;
  return field;
}

void log_debug(const char* message,
               std::span<const plainroot_log_field_v1> fields = {}) {
  (void)plainroot::core::logging::write(PLAINROOT_LOG_LEVEL_DEBUG,
                                      "visualizer-view", message, fields);
}

float linear_srgb_component(float component) {
  const float bounded = std::clamp(component, 0.0F, 1.0F);
  return bounded <= 0.04045F
      ? bounded / 12.92F
      : std::pow((bounded + 0.055F) / 1.055F, 2.4F);
}

float relative_luminance(const float rgba[4]) {
  return 0.2126F * linear_srgb_component(rgba[0]) +
         0.7152F * linear_srgb_component(rgba[1]) +
         0.0722F * linear_srgb_component(rgba[2]);
}

bool is_dark_theme(const plainroot_ui_theme_v1& theme) {
  // UI theme v1 has no explicit scheme field; infer it from paired content
  // and surface roles so every render follows a changed host theme.
  return relative_luminance(theme.colors[PLAINROOT_UI_COLOR_TEXT_PRIMARY]) >
         relative_luminance(theme.colors[PLAINROOT_UI_COLOR_SURFACE]);
}

}  // namespace

LuaBarsView::~LuaBarsView() {
  if (view_ != nullptr) plainroot_canvas_lua_view_destroy(view_);
}

bool LuaBarsView::initialize(const char* script_path, std::string* error) {
  if (script_path == nullptr || script_path[0] == '\0') {
    if (error != nullptr) *error = "visualizer Lua view path is empty";
    return false;
  }
  plainroot_canvas_lua_options_v1 options{};
  options.struct_size = sizeof(options);
  if (plainroot_canvas_lua_options_default_v1(&options) !=
      PLAINROOT_CANVAS_LUA_RESULT_OK) {
    if (error != nullptr) *error = "unable to initialize Lua canvas options";
    return false;
  }
  // Spectrum trace curves can each expand into many clipped line segments.
  // Allow the canvas API's full bounded command budget for energetic frames
  // and several overlaid traces.
  options.max_commands_per_call = 65'536;
  view_ = plainroot_canvas_lua_view_create_v1(&options);
  if (view_ == nullptr) {
    if (error != nullptr) *error = "unable to create Lua canvas view";
    return false;
  }
  return select_view(script_path, error);
}

bool LuaBarsView::select_view(const char* script_path, std::string* error) {
  char message[512]{};
  if (view_ == nullptr || script_path == nullptr || script_path[0] == '\0' ||
      plainroot_canvas_lua_view_load_v1(view_, script_path, message,
                                      sizeof(message)) !=
          PLAINROOT_CANVAS_LUA_RESULT_OK) {
    const char* detail = message[0] == '\0'
        ? "unable to load visualizer Lua view" : message;
    if (error != nullptr) *error = detail;
    if (debug_) {
      const auto path_field = string_field(
          "path", script_path == nullptr ? "(null)" : script_path);
      const auto error_field = string_field("error", detail);
      const plainroot_log_field_v1 fields[] = {path_field, error_field};
      log_debug("Lua view load failed", fields);
    }
    return false;
  }
  uint32_t requested_bar_count = 0;
  if (plainroot_canvas_lua_view_get_bar_count_v1(
          view_, &requested_bar_count) != PLAINROOT_CANVAS_LUA_RESULT_OK) {
    if (error != nullptr) *error = "unable to read view bar_count metadata";
    return false;
  }
  selected_path_ = script_path;
  requested_bar_count_ = requested_bar_count;
  render_logged_ = false;
  render_metrics_started_ = {};
  render_metrics_frames_ = 0;
  render_metrics_commands_ = 0;
  render_metrics_time_ms_ = 0.0;
  if (debug_) {
    const auto path_field = string_field("path", script_path);
    log_debug("Lua view loaded", std::span(&path_field, 1));
  }
  return true;
}

void LuaBarsView::set_audio_data(
    const std::array<double, kBarCount>& bars,
    const std::array<double, kWaveformSampleCount>& waveform) noexcept {
  bars_ = bars;
  waveform_ = waveform;
}

void LuaBarsView::set_bars(
    const std::array<double, kBarCount>& bars) noexcept {
  bars_ = bars;
}

int LuaBarsView::render_callback(void* user_data,
                                 const plainroot_ui_rect_v1* bounds,
                                 const plainroot_ui_theme_v1* theme,
                                 plainroot_render_command_list_v2* commands) {
  auto* self = static_cast<LuaBarsView*>(user_data);
  return self == nullptr ? 0 : self->render(bounds, theme, commands);
}

int LuaBarsView::render(const plainroot_ui_rect_v1* bounds,
                        const plainroot_ui_theme_v1* theme,
                        plainroot_render_command_list_v2* commands) {
  if (view_ == nullptr || bounds == nullptr || theme == nullptr ||
      commands == nullptr || bounds->width <= 0.0F || bounds->height <= 0.0F)
    return 0;
  const auto render_started = std::chrono::steady_clock::now();
  std::array<plainroot_canvas_lua_value_v1, kBarCount> bar_entries{};
  std::array<plainroot_canvas_lua_value_v1,
      kWaveformSampleCount> waveform_entries{};
  for (auto& entry : bar_entries) {
    entry.struct_size = sizeof(entry);
    entry.type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
  }
  for (auto& entry : waveform_entries) {
    entry.struct_size = sizeof(entry);
    entry.type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
  }
  plainroot_canvas_lua_value_v1 bars{};
  bars.struct_size = sizeof(bars);
  bars.type = PLAINROOT_CANVAS_LUA_VALUE_ARRAY;
  bars.name = "bars";
  bars.name_length = 4;
  bars.children = bar_entries.data();
  bars.child_count = std::min<uint32_t>(requested_bar_count_,
      static_cast<uint32_t>(bar_entries.size()));
  plainroot_canvas_lua_value_v1 waveform{};
  waveform.struct_size = sizeof(waveform);
  waveform.type = PLAINROOT_CANVAS_LUA_VALUE_ARRAY;
  waveform.name = "waveform";
  waveform.name_length = 8;
  waveform.children = waveform_entries.data();
  waveform.child_count = static_cast<uint32_t>(waveform_entries.size());
  const plainroot_canvas_lua_value_v1 inputs[] = {bars, waveform};

  plainroot_canvas_lua_context_v1 context{};
  context.struct_size = sizeof(context);
  context.area = {sizeof(context.area), bounds->x, bounds->y,
                  bounds->width, bounds->height, 1.0F};
  context.theme.struct_size = sizeof(context.theme);
  if (is_dark_theme(*theme))
    context.theme.flags |= PLAINROOT_CANVAS_LUA_THEME_DARK;
  for (std::size_t role = 0; role < PLAINROOT_UI_COLOR_ROLE_COUNT; ++role)
    std::memcpy(context.theme.colors[role], theme->colors[role],
                sizeof(context.theme.colors[role]));
  context.data = inputs;
  context.data_count = 2;
  context.frame_index = frame_index_++;

  for (std::size_t index = 0; index < bars_.size(); ++index)
    bar_entries[index].number_value = std::clamp(bars_[index], 0.0, 1.0);
  for (std::size_t index = 0; index < waveform_.size(); ++index)
    waveform_entries[index].number_value =
        std::clamp(waveform_[index], -1.0, 1.0);

  char message[512]{};
  const auto commands_before =
      plainroot_render_command_list_v2_count(commands);
  const auto result = plainroot_canvas_lua_view_render_v1(
      view_, &context, commands, message, sizeof(message));
  if (result != PLAINROOT_CANVAS_LUA_RESULT_OK) {
    const std::string next_error = message[0] == '\0'
        ? "Lua visualizer rendering failed" : message;
    if (debug_ && next_error != error_) {
      const auto frame_field = uint64_field("frame", context.frame_index);
      const auto error_field = string_field("error", next_error.c_str());
      const plainroot_log_field_v1 fields[] = {frame_field, error_field};
      log_debug("Lua view render failed", fields);
    }
    error_ = next_error;
    return 0;
  }
  if (debug_ && !render_logged_) {
    const auto commands_after =
        plainroot_render_command_list_v2_count(commands);
    const auto path_field = string_field("path", selected_path_.c_str());
    const auto frame_field = uint64_field("frame", context.frame_index);
    const auto command_field = uint64_field(
        "commands", static_cast<uint64_t>(commands_after - commands_before));
    const plainroot_log_field_v1 fields[] = {
        path_field, frame_field, command_field};
    log_debug("Lua view rendered", fields);
    render_logged_ = true;
  }
  if (debug_) {
    const auto render_finished = std::chrono::steady_clock::now();
    if (render_metrics_started_ == std::chrono::steady_clock::time_point{})
      render_metrics_started_ = render_started;
    ++render_metrics_frames_;
    render_metrics_commands_ += static_cast<uint64_t>(
        plainroot_render_command_list_v2_count(commands) - commands_before);
    render_metrics_time_ms_ += std::chrono::duration<double, std::milli>(
        render_finished - render_started).count();
    const double elapsed_seconds = std::chrono::duration<double>(
        render_finished - render_metrics_started_).count();
    if (elapsed_seconds >= 1.0) {
      const auto path_field = string_field("view", selected_path_.c_str());
      const auto frames_field = double_field(
          "lua_render_fps", render_metrics_frames_ / elapsed_seconds);
      const auto average_time_field = double_field(
          "lua_render_average_ms",
          render_metrics_time_ms_ / render_metrics_frames_);
      const auto commands_field = double_field(
          "average_commands_per_frame",
          static_cast<double>(render_metrics_commands_) /
              render_metrics_frames_);
      const plainroot_log_field_v1 fields[] = {
          path_field, frames_field, average_time_field, commands_field};
      log_debug("Lua view render performance", fields);
      render_metrics_started_ = render_finished;
      render_metrics_frames_ = 0;
      render_metrics_commands_ = 0;
      render_metrics_time_ms_ = 0.0;
    }
  }
  if (debug_ && !error_.empty()) {
    const auto frame_field = uint64_field("frame", context.frame_index);
    log_debug("Lua view rendering recovered", std::span(&frame_field, 1));
  }
  error_.clear();
  return 1;
}

}  // namespace visualizer_test
