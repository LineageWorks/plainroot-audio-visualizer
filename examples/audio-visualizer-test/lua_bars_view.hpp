#pragma once

#include <plainroot/canvas_lua/canvas.h>
#include <plainroot/ui/widgets.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace visualizer_test {

class LuaBarsView final {
 public:
  static constexpr std::size_t kBarCount = 1024;
  static constexpr std::size_t kWaveformSampleCount = 2048;

  LuaBarsView() = default;
  ~LuaBarsView();
  LuaBarsView(const LuaBarsView&) = delete;
  LuaBarsView& operator=(const LuaBarsView&) = delete;

  bool initialize(const char* script_path, std::string* error);
  bool select_view(const char* script_path, std::string* error);
  uint32_t requested_bar_count() const noexcept { return requested_bar_count_; }
  void set_debug(bool enabled) noexcept { debug_ = enabled; }
  void set_audio_data(
      const std::array<double, kBarCount>& bars,
      const std::array<double, kWaveformSampleCount>& waveform) noexcept;
  void set_bars(const std::array<double, kBarCount>& bars) noexcept;
  static int render_callback(void* user_data,
                             const plainroot_ui_rect_v1* bounds,
                             const plainroot_ui_theme_v1* theme,
                             plainroot_render_command_list_v2* commands);

 private:
  int render(const plainroot_ui_rect_v1* bounds,
             const plainroot_ui_theme_v1* theme,
             plainroot_render_command_list_v2* commands);

  plainroot_canvas_lua_view* view_ = nullptr;
  std::array<double, kBarCount> bars_{};
  uint32_t requested_bar_count_ = 0;
  std::array<double, kWaveformSampleCount> waveform_{};
  uint64_t frame_index_ = 0;
  std::string error_;
  std::string selected_path_;
  bool render_logged_ = false;
  bool debug_ = false;
  std::chrono::steady_clock::time_point render_metrics_started_{};
  uint64_t render_metrics_frames_ = 0;
  uint64_t render_metrics_commands_ = 0;
  double render_metrics_time_ms_ = 0.0;
};

}  // namespace visualizer_test
