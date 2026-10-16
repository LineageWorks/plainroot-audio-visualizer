#include "audio_spectrum_processor.hpp"

#include <array>
#include <cstdio>

namespace {

bool expect(bool condition, const char* message) {
  if (condition) return true;
  std::fprintf(stderr, "%s\n", message);
  return false;
}

}  // namespace

int main() {
  visualizer_test::AudioSpectrumProcessor processor;
  std::string error;
  if (!processor.initialize(&error)) {
    std::fprintf(stderr, "unable to initialize processor: %s\n", error.c_str());
    return 1;
  }
  processor.set_bar_count(1);

  const std::array<double, 1> loud_spectrum{1.0};
  const std::array<double, 1> silent_spectrum{0.0};
  const std::array<float, 4> loud_waveform{1.0F, 1.0F, 1.0F, 1.0F};
  const std::array<float, 4> silent_waveform{};
  processor.process_snapshot(loud_spectrum.data(), loud_spectrum.size(), 1,
                             loud_waveform.data(), loud_waveform.size(), 0.0,
                             true);
  processor.process_snapshot(silent_spectrum.data(), silent_spectrum.size(), 1,
                             silent_waveform.data(), silent_waveform.size(),
                             0.016, true);
  const double after_snapshot = processor.snapshot()[0];
  const auto waveform_after_snapshot = processor.waveform_snapshot();

  processor.process_snapshot(silent_spectrum.data(), silent_spectrum.size(), 1,
                             silent_waveform.data(), silent_waveform.size(),
                             0.016, false);
  const double after_intermediate_tick = processor.snapshot()[0];
  const auto waveform_after_tick = processor.waveform_snapshot();

  return expect(after_intermediate_tick < after_snapshot,
                "smoothing did not advance between audio snapshots") &&
                 expect(waveform_after_tick == waveform_after_snapshot,
                        "intermediate ticks duplicated waveform samples")
             ? 0
             : 1;
}
