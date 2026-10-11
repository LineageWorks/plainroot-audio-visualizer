#pragma once

#include <plainroot/audio_visualizer/visualizer.h>

#include <limits>
#include <span>
#include <utility>

namespace plainroot::audio_visualizer {

using Result = ::plainroot_audio_visualizer_result_v1;
using Options = ::plainroot_audio_visualizer_options_v1;
using Frame = ::plainroot_audio_visualizer_frame_v1;

inline Options default_options() noexcept {
  Options options{};
  (void)::plainroot_audio_visualizer_options_default_v1(&options);
  return options;
}

class Visualizer final {
 public:
  explicit Visualizer(const Options& options) noexcept
      : handle_(::plainroot_audio_visualizer_create_v1(&options)) {}
  ~Visualizer() { ::plainroot_audio_visualizer_destroy(handle_); }

  Visualizer(const Visualizer&) = delete;
  Visualizer& operator=(const Visualizer&) = delete;

  Visualizer(Visualizer&& other) noexcept
      : handle_(std::exchange(other.handle_, nullptr)) {}
  Visualizer& operator=(Visualizer&& other) noexcept {
    if (this == &other) return *this;
    ::plainroot_audio_visualizer_destroy(handle_);
    handle_ = std::exchange(other.handle_, nullptr);
    return *this;
  }

  [[nodiscard]] bool valid() const noexcept { return handle_ != nullptr; }

  Result set_options(const Options& options) noexcept {
    return ::plainroot_audio_visualizer_set_options_v1(handle_, &options);
  }

  Result process(const Frame& frame, std::span<double> bars,
                 uint32_t* required_bars) const noexcept {
    if (bars.size() > std::numeric_limits<uint32_t>::max())
      return PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT;
    return ::plainroot_audio_visualizer_process_v1(
        handle_, &frame, bars.data(), static_cast<uint32_t>(bars.size()),
        required_bars);
  }

 private:
  ::plainroot_audio_visualizer* handle_ = nullptr;
};

}  // namespace plainroot::audio_visualizer
