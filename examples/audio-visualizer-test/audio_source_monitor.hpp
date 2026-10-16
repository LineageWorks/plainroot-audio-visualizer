#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace visualizer_test {

struct AudioSource {
  std::string label;
  std::string node_name;
  bool sink_monitor = false;
};

enum class AudioHealth : uint8_t {
  connecting,
  disconnected,
  waiting_for_stream,
  stale,
  underrun,
  silent,
  live,
};

class AudioSourceMonitor final {
 public:
  static constexpr std::size_t kBarCount = 1024;
  static constexpr std::size_t kWaveformSampleCount = 2048;
  using BarsChangedFn = void (*)(
      void*, const std::array<double, kBarCount>&,
      const std::array<double, kWaveformSampleCount>&, AudioHealth);

  AudioSourceMonitor();
  ~AudioSourceMonitor();
  AudioSourceMonitor(const AudioSourceMonitor&) = delete;
  AudioSourceMonitor& operator=(const AudioSourceMonitor&) = delete;

  bool start(plainroot_toolkit_application* application,
             BarsChangedFn callback, void* user_data,
             std::string* error);
  void stop();
  const std::vector<AudioSource>& sources() const noexcept;
  bool select_source(std::size_t index);
  void set_bar_count(uint32_t bar_count) noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace visualizer_test
