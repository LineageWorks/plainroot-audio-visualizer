#include "audio_health.hpp"

#include <chrono>
#include <cstdio>

namespace {

using visualizer_test::AudioHealth;
using visualizer_test::AudioHealthTracker;
using Clock = AudioHealthTracker::Clock;

bool expect(const char* name, AudioHealth actual, AudioHealth expected) {
  if (actual == expected) return true;
  std::fprintf(stderr, "%s: health state mismatch\n", name);
  return false;
}

}  // namespace

int main() {
  bool passed = true;
  AudioHealthTracker tracker;
  const auto start = Clock::time_point(std::chrono::seconds(20));

  passed &= expect("initial", tracker.current(), AudioHealth::connecting);
  passed &= expect("connecting", tracker.update(AudioHealth::connecting,
      true, false, false, 1, start), AudioHealth::connecting);
  passed &= expect("disconnected", tracker.update(AudioHealth::disconnected,
      true, false, false, 2, start), AudioHealth::disconnected);
  passed &= expect("waiting", tracker.update(AudioHealth::waiting_for_stream,
      false, false, false, 0, start), AudioHealth::waiting_for_stream);
  tracker.reset();
  passed &= expect("waiting for first snapshot",
      tracker.update(AudioHealth::waiting_for_stream, true, false, false, 0,
                     start),
      AudioHealth::waiting_for_stream);
  passed &= expect("live", tracker.update(AudioHealth::waiting_for_stream,
      true, false, false, 1, start), AudioHealth::live);
  passed &= expect("silent", tracker.update(AudioHealth::waiting_for_stream,
      true, true, false, 2, start + std::chrono::milliseconds(100)),
      AudioHealth::silent);
  passed &= expect("underrun", tracker.update(AudioHealth::waiting_for_stream,
      true, true, true, 3, start + std::chrono::milliseconds(200)),
      AudioHealth::underrun);
  passed &= expect("fresh sequence", tracker.update(AudioHealth::waiting_for_stream,
      true, false, false, 4, start + std::chrono::seconds(2)),
      AudioHealth::live);
  passed &= expect("stale boundary", tracker.update(AudioHealth::waiting_for_stream,
      true, false, false, 4, start + std::chrono::seconds(3)),
      AudioHealth::live);
  passed &= expect("stale", tracker.update(AudioHealth::waiting_for_stream,
      true, false, false, 4, start + std::chrono::milliseconds(3001)),
      AudioHealth::stale);

  tracker.reset();
  passed &= expect("reset", tracker.current(), AudioHealth::connecting);
  return passed ? 0 : 1;
}
