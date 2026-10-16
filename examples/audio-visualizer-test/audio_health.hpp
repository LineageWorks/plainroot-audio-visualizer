#pragma once

#include <chrono>
#include <cstdint>

namespace visualizer_test {

enum class AudioHealth : std::uint8_t {
  connecting,
  disconnected,
  waiting_for_stream,
  stale,
  underrun,
  silent,
  live,
};

class AudioHealthTracker final {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr auto kStaleAfter = std::chrono::seconds(1);

  void reset() noexcept {
    last_sequence_ = 0;
    last_snapshot_ = {};
    state_ = AudioHealth::connecting;
  }

  AudioHealth current() const noexcept { return state_; }

  AudioHealth update(AudioHealth connection_state, bool is_streaming,
                     bool is_silent, bool has_underrun,
                     std::uint64_t sequence, Clock::time_point now) noexcept {
    if (connection_state == AudioHealth::connecting ||
        connection_state == AudioHealth::disconnected) {
      state_ = connection_state;
      return state_;
    }

    if (sequence != 0 && sequence != last_sequence_) {
      last_sequence_ = sequence;
      last_snapshot_ = now;
    }
    if (!is_streaming || last_snapshot_ == Clock::time_point{}) {
      state_ = AudioHealth::waiting_for_stream;
    } else if (now - last_snapshot_ > kStaleAfter) {
      state_ = AudioHealth::stale;
    } else if (has_underrun) {
      state_ = AudioHealth::underrun;
    } else if (is_silent) {
      state_ = AudioHealth::silent;
    } else {
      state_ = AudioHealth::live;
    }
    return state_;
  }

 private:
  AudioHealth state_ = AudioHealth::connecting;
  std::uint64_t last_sequence_ = 0;
  Clock::time_point last_snapshot_{};
};

}  // namespace visualizer_test
