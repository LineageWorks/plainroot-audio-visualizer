#include "audio_spectrum_processor.hpp"

#include <plainroot/audio_visualizer/visualizer.h>

#include <algorithm>
#include <cmath>

namespace visualizer_test {

AudioSpectrumProcessor::~AudioSpectrumProcessor() {
  if (visualizer_ != nullptr)
    plainroot_audio_visualizer_destroy(visualizer_);
}

bool AudioSpectrumProcessor::initialize(std::string* error) {
  plainroot_audio_visualizer_options_v2 options{};
  if (plainroot_audio_visualizer_options_default_v2(&options) !=
      PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
    if (error != nullptr) *error = "unable to initialize visualizer options";
    return false;
  }
  options.bar_count = static_cast<uint32_t>(AudioSourceMonitor::kBarCount);
  options.attack_seconds = 0.045;
  options.release_seconds = 0.18;
  visualizer_ = plainroot_audio_visualizer_create_v2(&options);
  if (visualizer_ == nullptr) {
    if (error != nullptr) *error = "unable to create audio visualizer";
    return false;
  }
  return true;
}

void AudioSpectrumProcessor::reset() noexcept {
  if (visualizer_ != nullptr)
    (void)plainroot_audio_visualizer_reset_v2(visualizer_);
  for (auto& bar : bars_) bar.store(0.0, std::memory_order_release);
  for (auto& sample : waveform_) sample.store(0.0, std::memory_order_release);
  waveform_write_index_.store(0, std::memory_order_release);
}

void AudioSpectrumProcessor::set_bar_count(uint32_t bar_count) noexcept {
  if (bar_count == 0) bar_count = 1;
  bar_count = std::min<uint32_t>(
      bar_count, static_cast<uint32_t>(AudioSourceMonitor::kBarCount));
  requested_bar_count_.store(bar_count, std::memory_order_release);
}

void AudioSpectrumProcessor::process_snapshot(const double* spectrum,
                                              std::size_t spectrum_bins,
                                              int spectrum_channels,
                                              const float* waveform,
                                              std::size_t waveform_frames,
                                              double delta_seconds,
                                              bool append_waveform) {
  if (visualizer_ == nullptr || spectrum == nullptr || spectrum_bins == 0 ||
      spectrum_channels <= 0 || waveform == nullptr || waveform_frames == 0)
    return;
  const uint32_t requested_bar_count =
      requested_bar_count_.load(std::memory_order_acquire);
  if (requested_bar_count != active_bar_count_) {
    plainroot_audio_visualizer_options_v2 options{};
    if (plainroot_audio_visualizer_options_default_v2(&options) ==
            PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
      options.bar_count = requested_bar_count;
      options.attack_seconds = 0.045;
      options.release_seconds = 0.18;
      if (plainroot_audio_visualizer_set_options_v2(visualizer_, &options) ==
          PLAINROOT_AUDIO_VISUALIZER_RESULT_OK)
        active_bar_count_ = requested_bar_count;
    }
  }
  std::size_t waveform_write_index =
      waveform_write_index_.load(std::memory_order_relaxed);
  double energy = 0.0;
  for (std::size_t frame = 0; frame < waveform_frames; ++frame) {
    const double value = std::clamp(static_cast<double>(waveform[frame]),
                                    -1.0, 1.0);
    energy += value * value;
    if (append_waveform) {
      waveform_[waveform_write_index].store(value, std::memory_order_relaxed);
      waveform_write_index = (waveform_write_index + 1) % waveform_.size();
    }
  }
  if (append_waveform)
    waveform_write_index_.store(waveform_write_index,
                                std::memory_order_release);
  plainroot_audio_visualizer_frame_v1 audio_frame{
      sizeof(plainroot_audio_visualizer_frame_v1), spectrum,
      static_cast<uint32_t>(spectrum_bins *
                            static_cast<std::size_t>(spectrum_channels)),
      static_cast<uint32_t>(spectrum_channels),
      std::clamp(std::sqrt(energy / static_cast<double>(waveform_frames)),
                 0.0, 1.0)};
  uint32_t required_bars = 0;
  plainroot_audio_visualizer_frame_v2 smoothed_frame{
      sizeof(plainroot_audio_visualizer_frame_v2), audio_frame.spectrum,
      audio_frame.spectrum_count, audio_frame.spectrum_channels,
      audio_frame.audio_level, delta_seconds};
  if (plainroot_audio_visualizer_process_v2(
          visualizer_, &smoothed_frame, visual_bars_.data(),
          static_cast<uint32_t>(visual_bars_.size()), &required_bars) ==
      PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
    for (std::size_t index = 0; index < visual_bars_.size(); ++index) {
      const double value = index < required_bars ? visual_bars_[index] : 0.0;
      bars_[index].store(value, std::memory_order_release);
    }
  }
}

std::array<double, AudioSourceMonitor::kBarCount>
AudioSpectrumProcessor::snapshot() const {
  std::array<double, AudioSourceMonitor::kBarCount> current{};
  for (std::size_t index = 0; index < current.size(); ++index)
    current[index] = bars_[index].load(std::memory_order_acquire);
  return current;
}

std::array<double, AudioSourceMonitor::kWaveformSampleCount>
AudioSpectrumProcessor::waveform_snapshot() const {
  std::array<double, AudioSourceMonitor::kWaveformSampleCount> current{};
  const std::size_t oldest =
      waveform_write_index_.load(std::memory_order_acquire);
  for (std::size_t index = 0; index < current.size(); ++index) {
    const std::size_t sample_index = (oldest + index) % waveform_.size();
    current[index] = waveform_[sample_index].load(std::memory_order_relaxed);
  }
  return current;
}

}  // namespace visualizer_test
