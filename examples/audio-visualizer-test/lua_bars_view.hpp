#pragma once

#include <lattice/canvas_lua/canvas.h>
#include <lattice/ui/widgets.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace visualizer_test {

class LuaBarsView final {
 public:
  static constexpr std::size_t kBarCount = 24;
  static constexpr std::size_t kWaveformSampleCount = 2048;

  LuaBarsView() = default;
  ~LuaBarsView();
  LuaBarsView(const LuaBarsView&) = delete;
  LuaBarsView& operator=(const LuaBarsView&) = delete;

  bool initialize(const char* script_path, std::string* error);
  bool select_view(const char* script_path, std::string* error);
  void set_debug(bool enabled) noexcept { debug_ = enabled; }
  void set_audio_data(
      const std::array<double, kBarCount>& bars,
      const std::array<double, kWaveformSampleCount>& waveform) noexcept;
  void set_bars(const std::array<double, kBarCount>& bars) noexcept;
  void set_wave_count(uint32_t count) noexcept;
  static int render_callback(void* user_data,
                             const lattice_ui_rect_v1* bounds,
                             const lattice_ui_theme_v1* theme,
                             lattice_render_command_list_v2* commands);

 private:
  int render(const lattice_ui_rect_v1* bounds,
             const lattice_ui_theme_v1* theme,
             lattice_render_command_list_v2* commands);

  lattice_canvas_lua_view* view_ = nullptr;
  std::array<double, kBarCount> bars_{};
  std::array<double, kWaveformSampleCount> waveform_{};
  uint32_t wave_count_ = 4;
  uint64_t frame_index_ = 0;
  std::string error_;
  std::string selected_path_;
  bool render_logged_ = false;
  bool debug_ = false;
};

}  // namespace visualizer_test
