#include "../lua_bars_view.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/ui.h>

#include <cmath>
#include <cstdio>
#include <string>

#ifndef PLAINROOT_AUDIO_VISUALIZER_THEME_FIXTURE
#error "Meson must provide the Lua theme fixture path"
#endif

namespace {

bool check_theme(visualizer_test::LuaBarsView& view, uint32_t preset,
                 uint32_t expected_color_role) {
  plainroot_ui_theme_v1 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v1(preset, &theme) !=
      PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "could not initialize UI theme preset %u\n", preset);
    return false;
  }

  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0.0F, 0.0F, 64.0F, 48.0F};
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) {
    std::fprintf(stderr, "could not create render command list\n");
    return false;
  }
  const int rendered = visualizer_test::LuaBarsView::render_callback(
      &view, &bounds, &theme, commands);
  bool passed = rendered != 0 &&
      plainroot_render_command_list_v2_count(commands) == 1;
  plainroot_render_command_v2 command{};
  command.struct_size = sizeof(command);
  if (passed)
    passed = plainroot_render_command_list_v2_get(commands, 0, &command) != 0 &&
        command.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE;
  if (passed) {
    for (uint32_t channel = 0; channel < 4; ++channel) {
      if (std::abs(command.base.color[channel] -
                   theme.colors[expected_color_role][channel]) > 0.0001F) {
        passed = false;
        break;
      }
    }
  }
  if (!passed)
    std::fprintf(stderr, "Lua view received the wrong palette for preset %u\n",
                 preset);
  plainroot_render_command_list_v2_destroy(commands);
  return passed;
}

}  // namespace

int main() {
  visualizer_test::LuaBarsView view;
  std::string error;
  if (!view.initialize(PLAINROOT_AUDIO_VISUALIZER_THEME_FIXTURE, &error)) {
    std::fprintf(stderr, "could not initialize Lua view: %s\n", error.c_str());
    return 1;
  }
  const bool dark_ok = check_theme(
      view, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_COLOR_FOCUS);
  const bool light_ok = check_theme(
      view, PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_COLOR_DANGER);
  return dark_ok && light_ok ? 0 : 1;
}
