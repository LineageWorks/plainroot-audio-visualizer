#include <plainroot/audio_visualizer/visualizer.h>
#include <plainroot/audio_visualizer/visualizer.hpp>

#include <array>
#include <cassert>
#include <cmath>
#include <limits>

namespace {

bool near(double actual, double expected, double tolerance = 1e-9) {
  return std::abs(actual - expected) <= tolerance;
}

plainroot_audio_visualizer* make_visualizer(uint32_t bars, double exponent,
                                            double threshold) {
  plainroot_audio_visualizer_options_v1 options{};
  assert(plainroot_audio_visualizer_options_default_v1(&options) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  options.bar_count = bars;
  options.display_exponent = exponent;
  options.audio_level_fallback_threshold = threshold;
  return plainroot_audio_visualizer_create_v1(&options);
}

void test_defaults_and_validation() {
  plainroot_audio_visualizer_options_v1 options{};
  assert(plainroot_audio_visualizer_options_default_v1(&options) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(options.bar_count == 24);
  auto* default_visualizer = plainroot_audio_visualizer_create_v1(&options);
  assert(default_visualizer != nullptr);
  plainroot_audio_visualizer_destroy(default_visualizer);

  options.bar_count = 0;
  assert(plainroot_audio_visualizer_create_v1(&options) == nullptr);
  assert(plainroot_audio_visualizer_options_default_v2(nullptr) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT);
  plainroot_audio_visualizer_options_v2 options_v2{};
  assert(plainroot_audio_visualizer_options_default_v2(&options_v2) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  options_v2.attack_seconds = std::numeric_limits<double>::quiet_NaN();
  assert(plainroot_audio_visualizer_create_v2(&options_v2) == nullptr);
}

void test_channel_averaging_and_uneven_grouping() {
  auto* visualizer = make_visualizer(2, 1.0, 0.0);
  assert(visualizer != nullptr);
  const std::array<double, 6> spectrum{0.1, 0.4, 0.8, 0.3, 0.6, 1.0};
  const plainroot_audio_visualizer_frame_v1 frame{
      sizeof(plainroot_audio_visualizer_frame_v1), spectrum.data(), 6, 2, 0.0};
  std::array<double, 2> bars{};
  uint32_t required = 0;
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(required == 2);
  // The first output covers source bin 0. The second covers source bins 1–2;
  // each source bin is channel-averaged before the band's peak is selected.
  assert(near(bars[0], 0.2));
  assert(near(bars[1], 0.9));
  plainroot_audio_visualizer_destroy(visualizer);
}

void test_raw_threshold_fallback_and_spectrum_clamping() {
  auto* visualizer = make_visualizer(2, 0.25, 0.0001);
  assert(visualizer != nullptr);
  const std::array<double, 2> quiet_spectrum{1e-8, 1e-8};
  const plainroot_audio_visualizer_frame_v1 fallback_frame{
      sizeof(plainroot_audio_visualizer_frame_v1), quiet_spectrum.data(), 2, 1,
      0.01};
  std::array<double, 2> bars{};
  uint32_t required = 0;
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &fallback_frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  // The fallback decision uses raw spectrum values, before x^0.25 boosts noise.
  assert(near(bars[0], std::pow(0.01, 0.25)));
  assert(near(bars[1], bars[0]));

  const std::array<double, 2> above_threshold{0.001, 0.001};
  const plainroot_audio_visualizer_frame_v1 spectrum_frame{
      sizeof(plainroot_audio_visualizer_frame_v1), above_threshold.data(), 2,
      1, 0.01};
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &spectrum_frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], std::pow(0.001, 0.25)));

  const std::array<double, 2> out_of_range{
      std::numeric_limits<double>::infinity(), 2.0};
  const plainroot_audio_visualizer_frame_v1 clamped_frame{
      sizeof(plainroot_audio_visualizer_frame_v1), out_of_range.data(), 2, 1,
      0.0};
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &clamped_frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], 0.0));
  assert(near(bars[1], 1.0));
  plainroot_audio_visualizer_destroy(visualizer);
}

void test_capacity_and_invalid_frames() {
  auto* visualizer = make_visualizer(3, 1.0, 0.0);
  assert(visualizer != nullptr);
  std::array<double, 2> spectrum{0.2, 0.8};
  plainroot_audio_visualizer_frame_v1 frame{
      sizeof(plainroot_audio_visualizer_frame_v1), spectrum.data(), 2, 1, 0.0};
  std::array<double, 3> bars{};
  uint32_t required = 0;
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &frame, bars.data(), 2, &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_BUFFER_TOO_SMALL);
  assert(required == 3);
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], 0.2));
  assert(near(bars[1], 0.2));
  assert(near(bars[2], 0.8));
  frame.audio_level = 2.0;
  assert(plainroot_audio_visualizer_process_v1(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT);
  plainroot_audio_visualizer_destroy(visualizer);
}

void test_opt_in_attack_release_smoothing() {
  plainroot_audio_visualizer_options_v2 options{};
  assert(plainroot_audio_visualizer_options_default_v2(&options) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  options.bar_count = 1;
  options.display_exponent = 1.0;
  options.audio_level_fallback_threshold = 0.0;
  options.attack_seconds = 0.1;
  options.release_seconds = 0.2;
  auto* visualizer = plainroot_audio_visualizer_create_v2(&options);
  assert(visualizer != nullptr);

  std::array<double, 1> spectrum{0.2};
  plainroot_audio_visualizer_frame_v2 frame{
      sizeof(plainroot_audio_visualizer_frame_v2), spectrum.data(), 1, 1, 0.0,
      0.0};
  std::array<double, 1> bars{};
  uint32_t required = 0;
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], 0.2));  // First frame initializes without a ramp.

  spectrum[0] = 1.0;
  frame.delta_seconds = 0.1;
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  const double attacked = 0.2 + 0.8 * (1.0 - std::exp(-1.0));
  assert(near(bars[0], attacked));

  spectrum[0] = 0.0;
  frame.delta_seconds = 0.0;
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], attacked));  // Zero elapsed time does not advance.

  frame.delta_seconds = 0.2;
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], attacked * std::exp(-1.0)));

  frame.delta_seconds = std::numeric_limits<double>::infinity();
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT);
  assert(plainroot_audio_visualizer_reset_v2(visualizer) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  spectrum[0] = 0.4;
  frame.delta_seconds = 0.0;
  assert(plainroot_audio_visualizer_process_v2(
             visualizer, &frame, bars.data(), bars.size(), &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(near(bars[0], 0.4));
  plainroot_audio_visualizer_destroy(visualizer);
}

void test_cpp_wrapper() {
  auto options = plainroot::audio_visualizer::default_options_v2();
  options.bar_count = 1;
  options.display_exponent = 1.0;
  plainroot::audio_visualizer::Visualizer visualizer(options);
  assert(visualizer.valid());
  const std::array<double, 1> spectrum{0.6};
  const plainroot::audio_visualizer::FrameV2 frame{
      sizeof(plainroot_audio_visualizer_frame_v2), spectrum.data(), 1, 1, 0.0,
      0.1};
  std::array<double, 1> bars{};
  uint32_t required = 0;
  assert(visualizer.process(frame, bars, &required) ==
         PLAINROOT_AUDIO_VISUALIZER_RESULT_OK);
  assert(required == 1 && near(bars[0], 0.6));
}

}  // namespace

int main() {
  test_defaults_and_validation();
  test_channel_averaging_and_uneven_grouping();
  test_raw_threshold_fallback_and_spectrum_clamping();
  test_capacity_and_invalid_frames();
  test_opt_in_attack_release_smoothing();
  test_cpp_wrapper();
}
