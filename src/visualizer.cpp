#include <plainroot/audio_visualizer/visualizer.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <new>
#include <vector>

struct plainroot_audio_visualizer {
  plainroot_audio_visualizer_options_v1 options{};
  double attack_seconds = 0.0;
  double release_seconds = 0.0;
  std::vector<double> previous_bars;
  bool has_previous_bars = false;
  bool stateful_v2 = false;
};

namespace {

bool valid_options(const plainroot_audio_visualizer_options_v1* options) {
  return options != nullptr && options->struct_size >= sizeof(*options) &&
         options->bar_count > 0 &&
         options->bar_count <= PLAINROOT_AUDIO_VISUALIZER_MAX_BARS &&
         std::isfinite(options->display_exponent) &&
         options->display_exponent > 0.0 &&
         options->display_exponent <= 4.0 &&
         std::isfinite(options->audio_level_fallback_threshold) &&
         options->audio_level_fallback_threshold >= 0.0 &&
         options->audio_level_fallback_threshold <= 1.0;
}

bool valid_options(const plainroot_audio_visualizer_options_v2* options) {
  return options != nullptr && options->struct_size >= sizeof(*options) &&
         options->bar_count > 0 &&
         options->bar_count <= PLAINROOT_AUDIO_VISUALIZER_MAX_BARS &&
         std::isfinite(options->display_exponent) &&
         options->display_exponent > 0.0 && options->display_exponent <= 4.0 &&
         std::isfinite(options->audio_level_fallback_threshold) &&
         options->audio_level_fallback_threshold >= 0.0 &&
         options->audio_level_fallback_threshold <= 1.0 &&
         std::isfinite(options->attack_seconds) && options->attack_seconds >= 0.0 &&
         options->attack_seconds <= 10.0 &&
         std::isfinite(options->release_seconds) && options->release_seconds >= 0.0 &&
         options->release_seconds <= 10.0;
}

double clamp_level(double value) {
  return std::clamp(value, 0.0, 1.0);
}

double display_level(double value, double exponent) {
  return std::pow(clamp_level(value), exponent);
}

plainroot_audio_visualizer_result_v1 process_levels(
    const plainroot_audio_visualizer* visualizer,
    const plainroot_audio_visualizer_frame_v1* frame, double* bars,
    uint32_t bars_capacity, uint32_t* required_bars) {
  if (visualizer == nullptr || frame == nullptr || required_bars == nullptr ||
      frame->struct_size < sizeof(*frame) ||
      (frame->spectrum_count != 0 && frame->spectrum == nullptr) ||
      !std::isfinite(frame->audio_level) || frame->audio_level < 0.0 ||
      frame->audio_level > 1.0 ||
      (frame->spectrum_count != 0 &&
       (frame->spectrum_channels == 0 ||
        frame->spectrum_count % frame->spectrum_channels != 0)))
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  const uint32_t bar_count = visualizer->options.bar_count;
  *required_bars = bar_count;
  if (bars == nullptr || bars_capacity < bar_count)
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_BUFFER_TOO_SMALL;

  const uint32_t channels = frame->spectrum_count == 0
                                ? 1
                                : frame->spectrum_channels;
  const uint32_t source_bins = frame->spectrum_count / channels;
  double raw_spectrum_peak = 0.0;
  for (uint32_t bar = 0; bar < bar_count; ++bar) {
    double value = 0.0;
    if (source_bins != 0) {
      const uint32_t begin = static_cast<uint32_t>(
          (static_cast<uint64_t>(bar) * source_bins) / bar_count);
      const uint32_t end = static_cast<uint32_t>(
          (static_cast<uint64_t>(bar + 1) * source_bins) / bar_count);
      for (uint32_t source = begin;
           source < (end > begin ? end : begin + 1); ++source) {
        double channel_sum = 0.0;
        uint32_t samples = 0;
        for (uint32_t channel = 0; channel < channels; ++channel) {
          const uint32_t index = channel * source_bins + source;
          if (index < frame->spectrum_count) {
            const double sample = frame->spectrum[index];
            if (std::isfinite(sample)) {
              channel_sum += clamp_level(sample);
              ++samples;
            }
          }
        }
        if (samples != 0)
          value = std::max(value, channel_sum / static_cast<double>(samples));
      }
    }
    raw_spectrum_peak = std::max(raw_spectrum_peak, value);
    bars[bar] = display_level(value, visualizer->options.display_exponent);
  }
  if (raw_spectrum_peak <=
          visualizer->options.audio_level_fallback_threshold &&
      frame->audio_level >
          visualizer->options.audio_level_fallback_threshold) {
    const double fallback = display_level(
        frame->audio_level, visualizer->options.display_exponent);
    std::fill_n(bars, bar_count, fallback);
  }
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}

}  // namespace

extern "C" uint32_t plainroot_audio_visualizer_abi_version(void) {
  return PLAINROOT_AUDIO_VISUALIZER_ABI_VERSION;
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_options_default_v1(
    plainroot_audio_visualizer_options_v1* options) {
  if (options == nullptr) return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  options->struct_size = sizeof(*options);
  options->bar_count = 24;
  options->display_exponent = 0.25;
  options->audio_level_fallback_threshold = 0.0001;
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_options_default_v2(
    plainroot_audio_visualizer_options_v2* options) {
  if (options == nullptr) return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  options->struct_size = sizeof(*options);
  options->bar_count = 24;
  options->display_exponent = 0.25;
  options->audio_level_fallback_threshold = 0.0001;
  options->attack_seconds = 0.0;
  options->release_seconds = 0.0;
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}

extern "C" plainroot_audio_visualizer* plainroot_audio_visualizer_create_v1(
    const plainroot_audio_visualizer_options_v1* options) {
  if (!valid_options(options)) return nullptr;
  try {
    auto* visualizer = new plainroot_audio_visualizer;
    visualizer->options = *options;
    visualizer->options.struct_size = sizeof(visualizer->options);
    return visualizer;
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}

extern "C" void plainroot_audio_visualizer_destroy(
    plainroot_audio_visualizer* visualizer) {
  delete visualizer;
}

extern "C" plainroot_audio_visualizer* plainroot_audio_visualizer_create_v2(
    const plainroot_audio_visualizer_options_v2* options) {
  if (!valid_options(options)) return nullptr;
  try {
    auto visualizer = std::make_unique<plainroot_audio_visualizer>();
    visualizer->options = plainroot_audio_visualizer_options_v1{
        sizeof(plainroot_audio_visualizer_options_v1), options->bar_count,
        options->display_exponent, options->audio_level_fallback_threshold};
    visualizer->attack_seconds = options->attack_seconds;
    visualizer->release_seconds = options->release_seconds;
    visualizer->previous_bars.assign(options->bar_count, 0.0);
    visualizer->stateful_v2 = true;
    return visualizer.release();
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_set_options_v1(
    plainroot_audio_visualizer* visualizer,
    const plainroot_audio_visualizer_options_v1* options) {
  if (visualizer == nullptr || !valid_options(options))
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  visualizer->options = *options;
  visualizer->options.struct_size = sizeof(visualizer->options);
  visualizer->attack_seconds = 0.0;
  visualizer->release_seconds = 0.0;
  visualizer->previous_bars.clear();
  visualizer->has_previous_bars = false;
  visualizer->stateful_v2 = false;
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_set_options_v2(
    plainroot_audio_visualizer* visualizer,
    const plainroot_audio_visualizer_options_v2* options) {
  if (visualizer == nullptr || !valid_options(options))
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  try {
    std::vector<double> previous(options->bar_count, 0.0);
    visualizer->options = plainroot_audio_visualizer_options_v1{
        sizeof(plainroot_audio_visualizer_options_v1), options->bar_count,
        options->display_exponent, options->audio_level_fallback_threshold};
    visualizer->attack_seconds = options->attack_seconds;
    visualizer->release_seconds = options->release_seconds;
    visualizer->previous_bars = std::move(previous);
    visualizer->has_previous_bars = false;
    visualizer->stateful_v2 = true;
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_OUT_OF_MEMORY;
  }
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_reset_v2(
    plainroot_audio_visualizer* visualizer) {
  if (visualizer == nullptr ||
      !visualizer->stateful_v2 ||
      visualizer->previous_bars.size() != visualizer->options.bar_count)
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  std::fill(visualizer->previous_bars.begin(),
            visualizer->previous_bars.end(), 0.0);
  visualizer->has_previous_bars = false;
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_process_v1(
    const plainroot_audio_visualizer* visualizer,
    const plainroot_audio_visualizer_frame_v1* frame, double* bars,
    uint32_t bars_capacity, uint32_t* required_bars) {
  return process_levels(visualizer, frame, bars, bars_capacity, required_bars);
}

extern "C" plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_process_v2(
    plainroot_audio_visualizer* visualizer,
    const plainroot_audio_visualizer_frame_v2* frame, double* bars,
    uint32_t bars_capacity, uint32_t* required_bars) {
  if (visualizer == nullptr || frame == nullptr ||
      frame->struct_size < sizeof(*frame) ||
      !std::isfinite(frame->delta_seconds) || frame->delta_seconds < 0.0 ||
      frame->delta_seconds > 60.0 ||
      !visualizer->stateful_v2 ||
      visualizer->previous_bars.size() != visualizer->options.bar_count)
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
  const plainroot_audio_visualizer_frame_v1 input{
      sizeof(plainroot_audio_visualizer_frame_v1), frame->spectrum,
      frame->spectrum_count, frame->spectrum_channels, frame->audio_level};
  const auto result = process_levels(visualizer, &input, bars, bars_capacity,
                                    required_bars);
  if (result != PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) return result;
  if (!visualizer->has_previous_bars) {
    std::copy_n(bars, visualizer->options.bar_count,
                visualizer->previous_bars.begin());
    visualizer->has_previous_bars = true;
    return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
  }
  const double delta = frame->delta_seconds;
  for (uint32_t index = 0; index < visualizer->options.bar_count; ++index) {
    const double target = bars[index];
    const double previous = visualizer->previous_bars[index];
    const double time_constant = target > previous
        ? visualizer->attack_seconds : visualizer->release_seconds;
    const double coefficient = time_constant <= 0.0
        ? 1.0 : -std::expm1(-delta / time_constant);
    const double smoothed = previous + (target - previous) * coefficient;
    bars[index] = smoothed;
    visualizer->previous_bars[index] = smoothed;
  }
  return PLAINROOT_AUDIO_VISUALIZER_RESULT_OK;
}
