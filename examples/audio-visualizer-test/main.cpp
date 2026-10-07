#include "audio_source_monitor.hpp"
#include "audio_spectrum_processor.hpp"
#include "lua_bars_view.hpp"

#include <lattice/ui/ui.h>
#include <lattice/ui/widgets.h>
#include <lattice/toolkit/toolkit.h>
#include <lattice/core/log.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <vector>

namespace {

class LoggingLifetime final {
 public:
  ~LoggingLifetime() { lattice::core::logging::shutdown(); }
};

lattice_log_field_v1 string_field(const char* key, const char* value) {
  lattice_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = LATTICE_LOG_VALUE_STRING;
  field.value.string_value = value;
  return field;
}

lattice_log_field_v1 uint64_field(const char* key, uint64_t value) {
  lattice_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = LATTICE_LOG_VALUE_UINT64;
  field.value.uint64_value = value;
  return field;
}

lattice_log_field_v1 double_field(const char* key, double value) {
  lattice_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = LATTICE_LOG_VALUE_DOUBLE;
  field.value.double_value = value;
  return field;
}

void log(lattice_log_level_v1 level, std::string_view component,
         std::string_view message,
         std::span<const lattice_log_field_v1> fields = {}) {
  (void)lattice::core::logging::write(level, component, message, fields);
}

void log_debug(std::string_view component, std::string_view message,
               std::span<const lattice_log_field_v1> fields = {}) {
  log(LATTICE_LOG_LEVEL_DEBUG, component, message, fields);
}

void set_text(lattice_ui_widget* widget, const std::string& text) {
  if (widget != nullptr)
    (void)lattice_ui_widget_set_text_v1(
        widget, text.data(), static_cast<uint32_t>(text.size()));
}

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK;
}

class VisualizerTestApp final {
 public:
  ~VisualizerTestApp() {
    stop_audio();
    if (context_ != nullptr) lattice_ui_context_destroy(context_);
  }

  bool initialize(const std::string& font_path, bool debug,
                  std::string* error) {
    debug_ = debug;
    lua_view_.set_debug(debug_);
    log_debug("startup", "starting audio visualizer test");
    std::ifstream font(font_path, std::ios::binary);
    if (!font) {
      *error = "unable to open UI font: " + font_path;
      return false;
    }
    font_data_.assign(std::istreambuf_iterator<char>(font),
                      std::istreambuf_iterator<char>());
    if (font_data_.empty()) {
      *error = "UI font file is empty";
      return false;
    }

    lattice_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (lattice_ui_theme_default_v1(LATTICE_UI_THEME_DARK, &theme) !=
        LATTICE_UI_RESULT_OK) {
      *error = "unable to create the default UI theme";
      return false;
    }
    lattice_ui_context_options_v1 options{};
    options.struct_size = sizeof(options);
    options.theme = &theme;
    options.font_data = font_data_.data();
    options.font_data_size = font_data_.size();
    options.text_direction = LATTICE_UI_TEXT_LTR;
    options.language = "en-US";
    context_ = lattice_ui_context_create_v1(&options);
    if (context_ == nullptr) {
      *error = "unable to create UI context";
      return false;
    }
    if (!lua_view_.initialize(AUDIO_VISUALIZER_BARS_LUA_PATH, error))
      return false;
    return build_view(error);
  }

  lattice_ui_context* context() const noexcept { return context_; }
  void set_window(lattice_toolkit_window* window) noexcept { window_ = window; }

  bool start_audio(lattice_toolkit_application* application,
                   std::string* error) {
    application_ = application;
    monitor_ = std::make_unique<visualizer_test::AudioSourceMonitor>();
    if (!monitor_->start(application, bars_changed, this, error)) {
      if (error->empty()) *error = "PipeWire source discovery failed";
      set_text(status_, *error);
      return false;
    }

    const auto& sources = monitor_->sources();
    const auto count_field = uint64_field(
        "source_count", static_cast<uint64_t>(sources.size()));
    log_debug("audio-source", "discovered PipeWire sources",
              std::span(&count_field, 1));
    for (std::size_t index = 0; index < sources.size(); ++index) {
      const auto index_field = uint64_field("index", index);
      const auto label_field = string_field("label", sources[index].label.c_str());
      const auto node_field = string_field("node", sources[index].node_name.c_str());
      const auto monitor_field = uint64_field(
          "sink_monitor", sources[index].sink_monitor ? 1u : 0u);
      const lattice_log_field_v1 fields[] = {
          index_field, label_field, node_field, monitor_field};
      log_debug("audio-source", "available source", fields);
    }
    if (sources.empty()) {
      set_text(status_, "No PipeWire audio sources are available");
      auto* option = lattice_ui_list_box_option_create_v1(
          context_, "No sources available", 21, 0, 0.0F);
      return option != nullptr && add_child(source_dropdown_, option);
    }

    for (std::size_t index = 0; index < sources.size(); ++index) {
      if (index > static_cast<std::size_t>(INT32_MAX)) {
        *error = "too many audio sources to display";
        return false;
      }
      const auto& label = sources[index].label;
      auto* option = lattice_ui_list_box_option_create_v1(
          context_, label.c_str(), static_cast<uint32_t>(label.size()),
          static_cast<int32_t>(index), 0.0F);
      if (!add_child(source_dropdown_, option)) {
        *error = "unable to populate audio source selector";
        return false;
      }
    }
    if (lattice_ui_dropdown_set_value_v1(source_dropdown_, 0) !=
        LATTICE_UI_RESULT_OK) {
      *error = "unable to select the first audio source";
      return false;
    }
    set_text(status_, "Connecting to " + sources.front().label);
    return true;
  }

  void stop_audio() {
    if (monitor_ != nullptr) {
      monitor_->stop();
      monitor_.reset();
    }
    application_ = nullptr;
  }

 private:
  struct LevelsTask {
    VisualizerTestApp* owner;
    std::array<double, visualizer_test::AudioSourceMonitor::kBarCount> bars;
    std::array<double,
        visualizer_test::AudioSourceMonitor::kWaveformSampleCount> waveform;
  };

  bool build_view(std::string* error) {
    auto* root = lattice_ui_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
    auto* padding = lattice_ui_padding_create_v1(
        context_, 24.0F, 24.0F, 24.0F, 24.0F, 1.0F);
    auto* column = lattice_ui_box_create_v1(
        context_, LATTICE_UI_AXIS_VERTICAL, 16.0F, 1.0F);
    auto* visualizer = lattice_ui_scroll_area_create_v1(
        context_, 0.0F, 176.0F, 1.0F);
    if (!add_child(root, padding) || !add_child(padding, column)) {
      *error = "unable to create the visualizer test layout";
      return false;
    }

    constexpr std::string_view heading = "Audio Visualizer Test";
    constexpr std::string_view description =
        "A focused test of PipeWire source selection, Cava analysis, and "
        "lattice-audio-visualizer output.";
    auto* title = lattice_ui_label_create_v1(
        context_, heading.data(), static_cast<uint32_t>(heading.size()),
        LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
    auto* detail = lattice_ui_label_create_v1(
        context_, description.data(), static_cast<uint32_t>(description.size()),
        LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
    constexpr std::string_view source_heading = "Audio source";
    auto* source_label = lattice_ui_label_create_v1(
        context_, source_heading.data(),
        static_cast<uint32_t>(source_heading.size()),
        LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
    source_dropdown_ = lattice_ui_dropdown_create_v1(
        context_, "Discovering PipeWire sources…",
        static_cast<uint32_t>(std::string_view(
            "Discovering PipeWire sources…").size()),
        0.0F, source_changed, this);
    constexpr std::string_view view_heading = "Visualizer view";
    auto* view_label = lattice_ui_label_create_v1(
        context_, view_heading.data(),
        static_cast<uint32_t>(view_heading.size()),
        LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
    view_dropdown_ = lattice_ui_dropdown_create_v1(
        context_, "Bars", 4, 0.0F, view_changed, this);
    auto* bars_option = lattice_ui_list_box_option_create_v1(
        context_, "Bars", 4, 0, 0.0F);
    auto* wave_option = lattice_ui_list_box_option_create_v1(
        context_, "Wave", 4, 1, 0.0F);
    auto* wave_line_option = lattice_ui_list_box_option_create_v1(
        context_, "Wave line", 9, 2, 0.0F);
    auto* spectrum_waves_option = lattice_ui_list_box_option_create_v1(
        context_, "Spectrum waves", 14, 3, 0.0F);
    if (view_dropdown_ == nullptr || bars_option == nullptr ||
        wave_option == nullptr || wave_line_option == nullptr ||
        spectrum_waves_option == nullptr ||
        !add_child(view_dropdown_, bars_option) ||
        !add_child(view_dropdown_, wave_option) ||
        !add_child(view_dropdown_, wave_line_option) ||
        !add_child(view_dropdown_, spectrum_waves_option) ||
        lattice_ui_dropdown_set_value_v1(view_dropdown_, 0) !=
            LATTICE_UI_RESULT_OK) {
      *error = "unable to create visualizer view selector";
      return false;
    }
    constexpr std::string_view wave_count_label = "Spectrum wave lines";
    wave_count_slider_ = lattice_ui_slider_create_v1(
        context_, wave_count_label.data(),
        static_cast<uint32_t>(wave_count_label.size()), 1.0, 4.0, 1.0,
        4.0, 0.0F, wave_count_changed, this);
    if (wave_count_slider_ == nullptr) {
      *error = "unable to create spectrum wave count control";
      return false;
    }
    lua_view_.set_wave_count(4);
    constexpr std::string_view initial_view_status = "Showing Bars view";
    view_status_ = lattice_ui_label_create_v1(
        context_, initial_view_status.data(),
        static_cast<uint32_t>(initial_view_status.size()),
        LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
    constexpr std::string_view waiting_status = "Waiting for PipeWire";
    status_ = lattice_ui_label_create_v1(
        context_, waiting_status.data(),
        static_cast<uint32_t>(waiting_status.size()),
        LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
    if (visualizer == nullptr ||
        lattice_ui_widget_set_render_callback_v1(
            visualizer, visualizer_test::LuaBarsView::render_callback,
            &lua_view_) != LATTICE_UI_RESULT_OK) {
      *error = "unable to initialize bundled Lua visualizer view";
      return false;
    }
    if (!add_child(column, title) || !add_child(column, detail) ||
        !add_child(column, source_label) || !add_child(column, source_dropdown_) ||
        !add_child(column, view_label) || !add_child(column, view_dropdown_) ||
        !add_child(column, wave_count_slider_) ||
        !add_child(column, view_status_) ||
        !add_child(column, status_) || !add_child(column, visualizer)) {
      *error = "unable to create the visualizer test widgets";
      return false;
    }
    if (lattice_ui_context_set_root_v1(context_, root) != LATTICE_UI_RESULT_OK) {
      *error = "unable to set the visualizer test UI root";
      return false;
    }
    return true;
  }

  static void source_changed(void* user_data, lattice_ui_widget* dropdown) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    int32_t selected = 0;
    uint32_t has_value = 0;
    if (self == nullptr || self->monitor_ == nullptr ||
        lattice_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
            LATTICE_UI_RESULT_OK || has_value == 0 || selected < 0 ||
        static_cast<std::size_t>(selected) >= self->monitor_->sources().size())
      return;
    if (!self->monitor_->select_source(static_cast<std::size_t>(selected))) {
      const auto index_field = uint64_field("index", selected);
      log_debug("audio-source", "source selection queue failed",
                std::span(&index_field, 1));
      set_text(self->status_, "Unable to queue audio source selection");
      return;
    }
    set_text(self->status_, "Connecting to " + self->monitor_->sources()[
        static_cast<std::size_t>(selected)].label);
    const auto index_field = uint64_field("index", selected);
    const auto label_field = string_field(
        "label", self->monitor_->sources()[
            static_cast<std::size_t>(selected)].label.c_str());
    const lattice_log_field_v1 fields[] = {index_field, label_field};
    log_debug("audio-source", "selected source", fields);
  }

  static void view_changed(void* user_data, lattice_ui_widget* dropdown) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    int32_t selected = 0;
    uint32_t has_value = 0;
    if (self == nullptr ||
        lattice_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
            LATTICE_UI_RESULT_OK || has_value == 0 ||
        (selected < 0 || selected > 3))
      return;
    const char* path = selected == 0 ? AUDIO_VISUALIZER_BARS_LUA_PATH
        : selected == 1 ? AUDIO_VISUALIZER_WAVE_LUA_PATH
        : selected == 2 ? AUDIO_VISUALIZER_WAVE_LINE_LUA_PATH
                        : AUDIO_VISUALIZER_SPECTRUM_WAVES_LUA_PATH;
    const auto value_field = uint64_field("value", selected);
    const auto path_field = string_field("path", path);
    const lattice_log_field_v1 fields[] = {value_field, path_field};
    log_debug("visualizer-view", "view dropdown changed", fields);
    std::string error;
    if (!self->lua_view_.select_view(path, &error)) {
      set_text(self->view_status_, "Unable to load view: " + error);
      return;
    }
    const char* view_name = selected == 0 ? "bars"
        : selected == 1 ? "wave"
        : selected == 2 ? "wave-line" : "spectrum-waves";
    const char* status = selected == 0 ? "Showing Bars view"
        : selected == 1 ? "Showing Wave view"
        : selected == 2 ? "Showing Wave line view"
                        : "Showing Spectrum waves view";
    set_text(self->view_status_, status);
    const auto view_field = string_field(
        "view", view_name);
    log_debug("visualizer-view", "selected visualizer view",
              std::span(&view_field, 1));
  }

  static void wave_count_changed(void* user_data, lattice_ui_widget* slider) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    double value = 4.0;
    if (self != nullptr &&
        lattice_ui_slider_get_value_v1(slider, &value) == LATTICE_UI_RESULT_OK)
      self->lua_view_.set_wave_count(static_cast<uint32_t>(value + 0.5));
  }

  static void bars_changed(
      void* user_data,
      const std::array<double, visualizer_test::AudioSourceMonitor::kBarCount>& bars,
      const std::array<double,
          visualizer_test::AudioSourceMonitor::kWaveformSampleCount>& waveform) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    if (self == nullptr || self->application_ == nullptr) return;
    auto* task = new (std::nothrow) LevelsTask{self, bars, waveform};
    if (task == nullptr) return;
    if (lattice_toolkit_application_post_v1(
            self->application_, update_levels, task, destroy_levels) !=
        LATTICE_TOOLKIT_RESULT_OK)
      delete task;
  }

  static void update_levels(void* data) {
    const auto* task = static_cast<const LevelsTask*>(data);
    task->owner->lua_view_.set_audio_data(task->bars, task->waveform);
    if (task->owner->window_ != nullptr)
      (void)lattice_toolkit_window_request_redraw(task->owner->window_);
    if (task->owner->debug_) {
      const auto now = std::chrono::steady_clock::now();
      if (now - task->owner->last_audio_debug_ >= std::chrono::seconds(1)) {
        const auto [bar_min, bar_max] = std::minmax_element(
            task->bars.begin(), task->bars.end());
        const auto [wave_min, wave_max] = std::minmax_element(
            task->waveform.begin(), task->waveform.end());
        const auto bar_min_field = double_field("bar_min", *bar_min);
        const auto bar_max_field = double_field("bar_max", *bar_max);
        const auto wave_min_field = double_field("waveform_min", *wave_min);
        const auto wave_max_field = double_field("waveform_max", *wave_max);
        const lattice_log_field_v1 fields[] = {
            bar_min_field, bar_max_field, wave_min_field, wave_max_field};
        log_debug("audio", "audio snapshot updated", fields);
        task->owner->last_audio_debug_ = now;
      }
    }
  }

  static void destroy_levels(void* data) {
    delete static_cast<LevelsTask*>(data);
  }

  std::vector<uint8_t> font_data_;
  visualizer_test::LuaBarsView lua_view_;
  lattice_ui_context* context_ = nullptr;
  lattice_ui_widget* source_dropdown_ = nullptr;
  lattice_ui_widget* view_dropdown_ = nullptr;
  lattice_ui_widget* wave_count_slider_ = nullptr;
  lattice_ui_widget* view_status_ = nullptr;
  lattice_ui_widget* status_ = nullptr;
  lattice_toolkit_application* application_ = nullptr;
  lattice_toolkit_window* window_ = nullptr;
  std::unique_ptr<visualizer_test::AudioSourceMonitor> monitor_;
  bool debug_ = false;
  std::chrono::steady_clock::time_point last_audio_debug_{};
};

}  // namespace

int main(int argc, char** argv) {
  bool debug = false;
  std::string font_path = "/usr/share/fonts/TTF/DejaVuSans.ttf";
  bool font_path_set = false;
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument(argv[index]);
    if (argument == "--debug") {
      debug = true;
    } else if (argument == "--font") {
      if (++index >= argc) {
        std::fprintf(stderr, "Usage: %s [--debug] [--font PATH] [FONT_PATH]\n",
                     argv[0]);
        return 2;
      }
      font_path = argv[index];
      font_path_set = true;
    } else if (argument == "--help" || argument == "-h") {
      std::printf("Usage: %s [--debug] [--font PATH] [FONT_PATH]\n",
                  argv[0]);
      return 0;
    } else if (!argument.empty() && argument.front() == '-') {
      std::fprintf(stderr, "Unknown option: %s\n", argv[index]);
      return 2;
    } else if (!font_path_set) {
      font_path = argv[index];
      font_path_set = true;
    } else {
      std::fprintf(stderr, "Only one font path may be provided\n");
      return 2;
    }
  }

  std::string logging_error;
  const auto minimum_level =
      debug ? LATTICE_LOG_LEVEL_DEBUG : LATTICE_LOG_LEVEL_INFO;
  if (lattice::core::logging::configure(
          {"lattice-audio-visualizer-test", minimum_level},
          &logging_error) != LATTICE_LOG_RESULT_OK) {
    std::fprintf(stderr,
                 "lattice-audio-visualizer-test: unable to configure logging: %s\n",
                 logging_error.c_str());
    return 1;
  }
  LoggingLifetime logging_lifetime;
  log(LATTICE_LOG_LEVEL_INFO, "startup", "starting audio visualizer test");
  if (debug) log_debug("startup", "debug logging enabled");

  VisualizerTestApp ui;
  std::string error;
  if (!ui.initialize(font_path, debug, &error)) {
    log(LATTICE_LOG_LEVEL_ERROR, "startup", error);
    return 1;
  }

  std::array<char, 512> message{};
  lattice_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  auto* application = lattice_toolkit_application_create_v1(
      &application_options, message.data(), message.size());
  if (application == nullptr) {
    log(LATTICE_LOG_LEVEL_ERROR, "application", message.data());
    return 1;
  }

  lattice_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Lattice Audio Visualizer Test";
  window_options.app_id = "org.lattice.AudioVisualizerTest";
  window_options.initial_width = 800;
  window_options.initial_height = 480;
  window_options.minimum_width = 480;
  window_options.minimum_height = 320;
  window_options.ui_context = ui.context();
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;

  lattice_toolkit_window* window = nullptr;
  if (lattice_toolkit_window_create_v1(
          application, &window_options, nullptr, nullptr, &window,
          message.data(), message.size()) != LATTICE_TOOLKIT_RESULT_OK) {
    log(LATTICE_LOG_LEVEL_ERROR, "window", message.data());
    lattice_toolkit_application_destroy(application);
    return 1;
  }

  ui.set_window(window);
  if (!ui.start_audio(application, &error)) {
    log(LATTICE_LOG_LEVEL_ERROR, "audio-source", error);
  }
  const auto result = lattice_toolkit_application_run_v1(
      application, message.data(), message.size());
  ui.stop_audio();
  if (result != LATTICE_TOOLKIT_RESULT_OK)
    log(LATTICE_LOG_LEVEL_ERROR, "application", message.data());
  else
    log(LATTICE_LOG_LEVEL_INFO, "application", "application stopped");
  lattice_toolkit_window_destroy(window);
  lattice_toolkit_application_destroy(application);
  return result == LATTICE_TOOLKIT_RESULT_OK ? 0 : 1;
}
