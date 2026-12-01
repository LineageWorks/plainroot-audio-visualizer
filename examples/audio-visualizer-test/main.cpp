#include "audio_source_monitor.hpp"
#include "audio_spectrum_processor.hpp"
#include "lua_bars_view.hpp"
#include "i18n.hpp"

#include <plainroot/ui/ui.h>
#include <plainroot/ui/widgets.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/core/log.hpp>
#include <plainroot/i18n/i18n.h>

#include <algorithm>
#include <array>
#include <climits>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <vector>

namespace {

class LoggingLifetime final {
 public:
  ~LoggingLifetime() { plainroot::core::logging::shutdown(); }
};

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

void log(plainroot_log_level_v1 level, std::string_view component,
         std::string_view message,
         std::span<const plainroot_log_field_v1> fields = {}) {
  (void)plainroot::core::logging::write(level, component, message, fields);
}

void log_debug(std::string_view component, std::string_view message,
               std::span<const plainroot_log_field_v1> fields = {}) {
  log(PLAINROOT_LOG_LEVEL_DEBUG, component, message, fields);
}

void set_text(plainroot_ui_widget* widget, const std::string& text) {
  if (widget != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        widget, text.data(), static_cast<uint32_t>(text.size()));
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK;
}

class VisualizerTestApp final {
 public:
  ~VisualizerTestApp() {
    stop_audio();
    if (context_ != nullptr) plainroot_ui_context_destroy(context_);
  }

  bool initialize(const std::string& font_path, bool debug,
                  std::string_view initial_view,
                  std::string_view initial_theme, std::string* error) {
    debug_ = debug;
    lua_view_.set_debug(debug_);
    log_debug("startup", "starting audio visualizer test");
    plainroot_toolkit_font_resolver_options_v1 resolver{};
    resolver.struct_size = sizeof(resolver);
    resolver.language = plainroot_i18n_language_tag_v1();
    resolver.font_file_utf8 = font_path.empty() ? nullptr : font_path.c_str();
    std::unique_ptr<plainroot_toolkit_font_set, decltype(&plainroot_toolkit_font_set_destroy)> fonts{
        plainroot_toolkit_font_set_create_v1(&resolver), plainroot_toolkit_font_set_destroy};
    if (!fonts) {
      *error = "unable to resolve UI fonts";
      return false;
    }

    plainroot_ui_theme_v3 theme{};
    theme.struct_size = sizeof(theme);
    const uint32_t theme_preset =
        initial_theme.empty() || initial_theme == "dark"
            ? PLAINROOT_UI_THEME_DARK
            : initial_theme == "light" ? PLAINROOT_UI_THEME_LIGHT : 0;
    if (theme_preset == 0) {
      *error = "PLAINROOT_AUDIO_VISUALIZER_TEST_THEME must be light or dark";
      return false;
    }
    if (plainroot_ui_theme_default_v3(theme_preset, &theme) !=
        PLAINROOT_UI_RESULT_OK) {
      *error = "unable to create the default UI theme";
      return false;
    }
    plainroot_ui_context_options_v5 options{};
    options.struct_size = sizeof(options);
    options.base.struct_size = sizeof(options.base);
    options.base.base.struct_size = sizeof(options.base.base);
    options.base.base.base.struct_size = sizeof(options.base.base.base);
    options.base.base.base.base.struct_size = sizeof(options.base.base.base.base);
    options.base.base.base.base.text_direction =
        plainroot_i18n_get_layout_direction_v1() ==
                PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
            ? PLAINROOT_UI_TEXT_RTL
            : PLAINROOT_UI_TEXT_LTR;
    options.base.base.base.base.language = plainroot_i18n_language_tag_v1();
    options.base.theme = &theme;
    context_ = plainroot_toolkit_ui_context_create_with_fonts_v1(fonts.get(), &options);
    if (context_ == nullptr) {
      *error = "unable to create UI context";
      return false;
    }
    if (!lua_view_.initialize(AUDIO_VISUALIZER_BARS_LUA_PATH, error))
      return false;
    if (!build_view(error)) return false;
    return initial_view.empty() || select_initial_view(initial_view, error);
  }

  plainroot_ui_context* context() const noexcept { return context_; }
  void set_window(plainroot_toolkit_window* window) noexcept { window_ = window; }

  bool start_audio(plainroot_toolkit_application* application,
                   std::string* error) {
    application_ = application;
    monitor_ = std::make_unique<visualizer_test::AudioSourceMonitor>();
    monitor_->set_bar_count(lua_view_.requested_bar_count());
    if (!monitor_->start(application, bars_changed, this, error)) {
      if (error->empty()) *error = "PipeWire source discovery failed";
      set_text(status_, _("PipeWire source discovery failed"));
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
      const plainroot_log_field_v1 fields[] = {
          index_field, label_field, node_field, monitor_field};
      log_debug("audio-source", "available source", fields);
    }
    if (sources.empty()) {
      const std::string unavailable = _("No PipeWire audio sources are available");
      set_text(status_, unavailable);
      auto* option = plainroot_ui_list_box_option_create_v1(
          context_, unavailable.data(), static_cast<uint32_t>(unavailable.size()), 0, 0.0F);
      return option != nullptr && add_child(source_dropdown_, option) &&
             plainroot_ui_dropdown_set_value_v1(source_dropdown_, 0) == PLAINROOT_UI_RESULT_OK;
    }

    for (std::size_t index = 0; index < sources.size(); ++index) {
      if (index > static_cast<std::size_t>(INT32_MAX)) {
        *error = "too many audio sources to display";
        return false;
      }
      const auto& label = sources[index].label;
      auto* option = plainroot_ui_list_box_option_create_v1(
          context_, label.c_str(), static_cast<uint32_t>(label.size()),
          static_cast<int32_t>(index), 0.0F);
      if (!add_child(source_dropdown_, option)) {
        *error = "unable to populate audio source selector";
        return false;
      }
    }
    if (plainroot_ui_dropdown_set_value_v1(source_dropdown_, 0) !=
        PLAINROOT_UI_RESULT_OK) {
      *error = "unable to select the first audio source";
      return false;
    }
    set_text(status_, _("Connecting to audio source"));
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
  bool select_initial_view(std::string_view name, std::string* error) {
    const int32_t value = name == "bars" ? 0
        : name == "wave" ? 1
        : name == "wave-line" ? 2
        : name == "spectrum-waves" ? 3 : -1;
    if (value < 0) {
      *error = "PLAINROOT_AUDIO_VISUALIZER_TEST_VIEW must be bars, wave, "
               "wave-line, or spectrum-waves";
      return false;
    }
    if (plainroot_ui_dropdown_set_value_v1(view_dropdown_, value) !=
        PLAINROOT_UI_RESULT_OK) {
      *error = "unable to select initial visualizer view";
      return false;
    }
    return true;
  }

  bool build_view(std::string* error) {
    auto* root = plainroot_ui_vertical_scroll_area_create_v1(
        context_, 0.0F, 0.0F, 1.0F);
    auto* padding = plainroot_ui_padding_create_v1(
        context_, 16.0F, 16.0F, 16.0F, 16.0F, 1.0F);
    auto* column = plainroot_ui_box_create_v1(
        context_, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
    auto* visualizer = plainroot_ui_scroll_area_create_v1(
        context_, 0.0F, 176.0F, 1.0F);
    if (!add_child(root, padding) || !add_child(padding, column)) {
      *error = "unable to create the visualizer test layout";
      return false;
    }

    const std::string_view heading = _("Audio Visualizer Test");
    const std::string_view description = _("PipeWire audio rendered through Canvas views.");
    auto* title = plainroot_ui_label_create_v1(
        context_, heading.data(), static_cast<uint32_t>(heading.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    auto* detail = plainroot_ui_label_create_v1(
        context_, description.data(), static_cast<uint32_t>(description.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
    const std::string_view source_heading = _("Audio source");
    auto* source_label = plainroot_ui_label_create_v1(
        context_, source_heading.data(),
        static_cast<uint32_t>(source_heading.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    const std::string_view discovering = _("Discovering PipeWire sources…");
    source_dropdown_ = plainroot_ui_dropdown_create_v1(
        context_, discovering.data(), static_cast<uint32_t>(discovering.size()),
        0.0F, source_changed, this);
    const std::string_view view_heading = _("Visualizer view");
    auto* view_label = plainroot_ui_label_create_v1(
        context_, view_heading.data(),
        static_cast<uint32_t>(view_heading.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    const std::string_view bars = _("Bars");
    view_dropdown_ = plainroot_ui_dropdown_create_v1(
        context_, bars.data(), static_cast<uint32_t>(bars.size()),
        0.0F, view_changed, this);
    auto make_option = [&](std::string_view name, int32_t value) {
      return plainroot_ui_list_box_option_create_v1(
          context_, name.data(), static_cast<uint32_t>(name.size()), value, 0.0F);
    };
    auto* bars_option = make_option(bars, 0);
    auto* wave_option = make_option(_("Wave"), 1);
    auto* wave_line_option = make_option(_("Wave line"), 2);
    auto* spectrum_waves_option = make_option(_("Spectrum waves"), 3);
    if (view_dropdown_ == nullptr || bars_option == nullptr ||
        wave_option == nullptr || wave_line_option == nullptr ||
        spectrum_waves_option == nullptr ||
        !add_child(view_dropdown_, bars_option) ||
        !add_child(view_dropdown_, wave_option) ||
        !add_child(view_dropdown_, wave_line_option) ||
        !add_child(view_dropdown_, spectrum_waves_option) ||
        plainroot_ui_dropdown_set_value_v1(view_dropdown_, 0) !=
            PLAINROOT_UI_RESULT_OK) {
      *error = "unable to create visualizer view selector";
      return false;
    }
    const std::string_view initial_view_status = _("Showing Bars view");
    view_status_ = plainroot_ui_label_create_v1(
        context_, initial_view_status.data(),
        static_cast<uint32_t>(initial_view_status.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
    const std::string_view waiting_status = _("Waiting for PipeWire");
    status_ = plainroot_ui_label_create_v1(
        context_, waiting_status.data(),
        static_cast<uint32_t>(waiting_status.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
    if (visualizer == nullptr ||
        plainroot_ui_widget_set_render_callback_v1(
            visualizer, visualizer_test::LuaBarsView::render_callback,
            &lua_view_) != PLAINROOT_UI_RESULT_OK) {
      *error = "unable to initialize bundled Lua visualizer view";
      return false;
    }
    if (!add_child(column, title) || !add_child(column, detail) ||
        !add_child(column, source_label) || !add_child(column, source_dropdown_) ||
        !add_child(column, view_label) || !add_child(column, view_dropdown_) ||
        !add_child(column, view_status_) ||
        !add_child(column, status_) || !add_child(column, visualizer)) {
      *error = "unable to create the visualizer test widgets";
      return false;
    }
    if (plainroot_ui_context_set_root_v1(context_, root) != PLAINROOT_UI_RESULT_OK) {
      *error = "unable to set the visualizer test UI root";
      return false;
    }
    return true;
  }

  static void source_changed(void* user_data, plainroot_ui_widget* dropdown) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    int32_t selected = 0;
    uint32_t has_value = 0;
    if (self == nullptr || self->monitor_ == nullptr ||
        plainroot_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
            PLAINROOT_UI_RESULT_OK || has_value == 0 || selected < 0 ||
        static_cast<std::size_t>(selected) >= self->monitor_->sources().size())
      return;
    if (!self->monitor_->select_source(static_cast<std::size_t>(selected))) {
      const auto index_field = uint64_field("index", selected);
      log_debug("audio-source", "source selection queue failed",
                std::span(&index_field, 1));
      set_text(self->status_, _("Unable to queue audio source selection"));
      return;
    }
    set_text(self->status_, _("Connecting to audio source"));
    const auto index_field = uint64_field("index", selected);
    const auto label_field = string_field(
        "label", self->monitor_->sources()[
            static_cast<std::size_t>(selected)].label.c_str());
    const plainroot_log_field_v1 fields[] = {index_field, label_field};
    log_debug("audio-source", "selected source", fields);
  }

  static void view_changed(void* user_data, plainroot_ui_widget* dropdown) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    int32_t selected = 0;
    uint32_t has_value = 0;
    if (self == nullptr ||
        plainroot_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
            PLAINROOT_UI_RESULT_OK || has_value == 0 ||
        (selected < 0 || selected > 3))
      return;
    const char* path = selected == 0 ? AUDIO_VISUALIZER_BARS_LUA_PATH
        : selected == 1 ? AUDIO_VISUALIZER_WAVE_LUA_PATH
        : selected == 2 ? AUDIO_VISUALIZER_WAVE_LINE_LUA_PATH
                        : AUDIO_VISUALIZER_SPECTRUM_WAVES_LUA_PATH;
    const auto value_field = uint64_field("value", selected);
    const auto path_field = string_field("path", path);
    const plainroot_log_field_v1 fields[] = {value_field, path_field};
    log_debug("visualizer-view", "view dropdown changed", fields);
    std::string error;
    if (!self->lua_view_.select_view(path, &error)) {
      set_text(self->view_status_, _("Unable to load the visualizer view"));
      log(PLAINROOT_LOG_LEVEL_ERROR, "visualizer-view", error);
      return;
    }
    if (self->monitor_ != nullptr)
      self->monitor_->set_bar_count(self->lua_view_.requested_bar_count());
    const char* view_name = selected == 0 ? "bars"
        : selected == 1 ? "wave"
        : selected == 2 ? "wave-line" : "spectrum-waves";
    const char* status = selected == 0 ? _("Showing Bars view")
        : selected == 1 ? _("Showing Wave view")
        : selected == 2 ? _("Showing Wave line view")
                        : _("Showing Spectrum waves view");
    set_text(self->view_status_, status);
    const auto view_field = string_field(
        "view", view_name);
    log_debug("visualizer-view", "selected visualizer view",
              std::span(&view_field, 1));
  }

  static void bars_changed(
      void* user_data,
      const std::array<double, visualizer_test::AudioSourceMonitor::kBarCount>& bars,
      const std::array<double,
          visualizer_test::AudioSourceMonitor::kWaveformSampleCount>& waveform,
      visualizer_test::AudioHealth health) {
    auto* self = static_cast<VisualizerTestApp*>(user_data);
    if (self == nullptr || self->application_ == nullptr) return;
    {
      std::lock_guard lock(self->pending_audio_mutex_);
      self->pending_bars_ = bars;
      self->pending_waveform_ = waveform;
      self->pending_health_ = health;
      if (self->audio_task_pending_) return;
      self->audio_task_pending_ = true;
    }
    if (plainroot_toolkit_application_post_v1(
            self->application_, update_levels, self, nullptr) !=
        PLAINROOT_TOOLKIT_RESULT_OK) {
      std::lock_guard lock(self->pending_audio_mutex_);
      self->audio_task_pending_ = false;
    }
  }

  static void update_levels(void* data) {
    auto* owner = static_cast<VisualizerTestApp*>(data);
    std::array<double, visualizer_test::AudioSourceMonitor::kBarCount> bars;
    std::array<double,
        visualizer_test::AudioSourceMonitor::kWaveformSampleCount> waveform;
    visualizer_test::AudioHealth health;
    {
      std::lock_guard lock(owner->pending_audio_mutex_);
      bars = owner->pending_bars_;
      waveform = owner->pending_waveform_;
      health = owner->pending_health_;
      owner->audio_task_pending_ = false;
    }
    owner->lua_view_.set_audio_data(bars, waveform);
    const char* status = _("Audio stream is live");
    switch (health) {
      case visualizer_test::AudioHealth::connecting:
        status = _("Connecting to audio source");
        break;
      case visualizer_test::AudioHealth::disconnected:
        status = _("Audio source disconnected");
        break;
      case visualizer_test::AudioHealth::waiting_for_stream:
        status = _("Waiting for audio stream");
        break;
      case visualizer_test::AudioHealth::stale:
        status = _("Audio snapshot is stale");
        break;
      case visualizer_test::AudioHealth::underrun:
        status = _("Audio stream underrun detected");
        break;
      case visualizer_test::AudioHealth::silent:
        status = _("No audio signal");
        break;
      case visualizer_test::AudioHealth::live:
        break;
    }
    set_text(owner->status_, status);
    if (owner->window_ != nullptr)
      (void)plainroot_toolkit_window_request_redraw(owner->window_);
    if (owner->debug_) {
      const auto now = std::chrono::steady_clock::now();
      if (now - owner->last_audio_debug_ >= std::chrono::seconds(1)) {
        const auto [bar_min, bar_max] = std::minmax_element(
            bars.begin(), bars.end());
        const auto [wave_min, wave_max] = std::minmax_element(
            waveform.begin(), waveform.end());
        const auto bar_min_field = double_field("bar_min", *bar_min);
        const auto bar_max_field = double_field("bar_max", *bar_max);
        const auto wave_min_field = double_field("waveform_min", *wave_min);
        const auto wave_max_field = double_field("waveform_max", *wave_max);
        const plainroot_log_field_v1 fields[] = {
            bar_min_field, bar_max_field, wave_min_field, wave_max_field};
        log_debug("audio", "audio snapshot updated", fields);
        owner->last_audio_debug_ = now;
      }
    }
  }

  visualizer_test::LuaBarsView lua_view_;
  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* source_dropdown_ = nullptr;
  plainroot_ui_widget* view_dropdown_ = nullptr;
  plainroot_ui_widget* view_status_ = nullptr;
  plainroot_ui_widget* status_ = nullptr;
  plainroot_toolkit_application* application_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  std::unique_ptr<visualizer_test::AudioSourceMonitor> monitor_;
  bool debug_ = false;
  std::mutex pending_audio_mutex_;
  std::array<double, visualizer_test::AudioSourceMonitor::kBarCount>
      pending_bars_{};
  std::array<double,
      visualizer_test::AudioSourceMonitor::kWaveformSampleCount>
      pending_waveform_{};
  visualizer_test::AudioHealth pending_health_ =
      visualizer_test::AudioHealth::connecting;
  bool audio_task_pending_ = false;
  std::chrono::steady_clock::time_point last_audio_debug_{};
};

}  // namespace

int main(int argc, char** argv) {
  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  i18n_options.fallback_language_tag = "en-US";
  std::array<char, 512> message{};
  if (plainroot_i18n_initialize_v1(&i18n_options, message.data(),
                                   message.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "%s\n", message.data());
    return 1;
  }
  if (plainroot_i18n_bind_domain_v1("plainroot-audio-visualizer-test", nullptr,
                                    message.data(), message.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "%s\n", message.data());
    return 1;
  }

  bool debug = false;
  std::string font_path;
  bool font_path_set = false;
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument(argv[index]);
    if (argument == "--debug") {
      debug = true;
    } else if (argument == "--font") {
      if (++index >= argc) {
        std::fprintf(stderr, _("Usage: %s [--debug] [--font PATH] [FONT_PATH]\n"),
                     argv[0]);
        return 2;
      }
      font_path = argv[index];
      font_path_set = true;
    } else if (argument == "--help" || argument == "-h") {
      std::printf(_("Usage: %s [--debug] [--font PATH] [FONT_PATH]\n"),
                  argv[0]);
      return 0;
    } else if (!argument.empty() && argument.front() == '-') {
      std::fprintf(stderr, _("Unknown option: %s\n"), argv[index]);
      return 2;
    } else if (!font_path_set) {
      font_path = argv[index];
      font_path_set = true;
    } else {
      std::fputs(_("Only one font path may be provided\n"), stderr);
      return 2;
    }
  }

  std::string logging_error;
  const auto minimum_level =
      debug ? PLAINROOT_LOG_LEVEL_DEBUG : PLAINROOT_LOG_LEVEL_INFO;
  if (plainroot::core::logging::configure(
          {"plainroot-audio-visualizer-test", minimum_level},
          &logging_error) != PLAINROOT_LOG_RESULT_OK) {
    std::fprintf(stderr,
                 "plainroot-audio-visualizer-test: unable to configure logging: %s\n",
                 logging_error.c_str());
    return 1;
  }
  LoggingLifetime logging_lifetime;
  log(PLAINROOT_LOG_LEVEL_INFO, "startup", "starting audio visualizer test");
  if (debug) log_debug("startup", "debug logging enabled");

  VisualizerTestApp ui;
  std::string error;
  const char* initial_view =
      std::getenv("PLAINROOT_AUDIO_VISUALIZER_TEST_VIEW");
  const char* initial_theme =
      std::getenv("PLAINROOT_AUDIO_VISUALIZER_TEST_THEME");
  if (!ui.initialize(font_path, debug,
                     initial_view == nullptr ? std::string_view{}
                                             : std::string_view(initial_view),
                     initial_theme == nullptr ? std::string_view{}
                                              : std::string_view(initial_theme),
                     &error)) {
    log(PLAINROOT_LOG_LEVEL_ERROR, "startup", error);
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  auto* application = plainroot_toolkit_application_create_v1(
      &application_options, message.data(), message.size());
  if (application == nullptr) {
    log(PLAINROOT_LOG_LEVEL_ERROR, "application", message.data());
    return 1;
  }

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = _("PlainrootDE Audio Visualizer Test");
  window_options.app_id = "org.plainroot.AudioVisualizerTest";
  window_options.initial_width = 800;
  window_options.initial_height = 480;
  window_options.minimum_width = 320;
  window_options.minimum_height = 320;
  window_options.ui_context = ui.context();
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;

  plainroot_toolkit_window* window = nullptr;
  if (plainroot_toolkit_window_create_v1(
          application, &window_options, nullptr, nullptr, &window,
          message.data(), message.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    log(PLAINROOT_LOG_LEVEL_ERROR, "window", message.data());
    plainroot_toolkit_application_destroy(application);
    return 1;
  }

  ui.set_window(window);
  if (!ui.start_audio(application, &error)) {
    log(PLAINROOT_LOG_LEVEL_ERROR, "audio-source", error);
  }
  const auto result = plainroot_toolkit_application_run_v1(
      application, message.data(), message.size());
  ui.stop_audio();
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    log(PLAINROOT_LOG_LEVEL_ERROR, "application", message.data());
  else
    log(PLAINROOT_LOG_LEVEL_INFO, "application", "application stopped");
  plainroot_toolkit_window_destroy(window);
  plainroot_toolkit_application_destroy(application);
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? 0 : 1;
}
