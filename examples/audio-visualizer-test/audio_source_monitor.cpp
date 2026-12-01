#include "audio_source_monitor.hpp"
#include "i18n.hpp"
#include "audio_spectrum_processor.hpp"

#include <plainroot/audio/audio.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <exception>
#include <format>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stop_token>
#include <string_view>
#include <thread>
#include <utility>

namespace visualizer_test {

namespace {

std::size_t next_utf8_boundary(std::string_view text,
                               std::size_t offset) noexcept {
  if (offset >= text.size()) return text.size();
  const auto lead = static_cast<unsigned char>(text[offset]);
  const std::size_t length = lead < 0x80 ? 1
      : (lead & 0xE0) == 0xC0 ? 2
      : (lead & 0xF0) == 0xE0 ? 3
      : (lead & 0xF8) == 0xF0 ? 4 : 1;
  if (offset + length > text.size()) return offset + 1;
  for (std::size_t index = 1; index < length; ++index) {
    if ((static_cast<unsigned char>(text[offset + index]) & 0xC0) != 0x80)
      return offset + 1;
  }
  return offset + length;
}

std::string compact_source_label(std::string_view label) {
  constexpr std::size_t kMaximumCodepoints = 36;
  std::size_t count = 0;
  for (std::size_t offset = 0; offset < label.size();
       offset = next_utf8_boundary(label, offset))
    ++count;
  if (count <= kMaximumCodepoints) return std::string(label);

  constexpr std::size_t kPrefixCodepoints = 23;
  constexpr std::size_t kSuffixCodepoints =
      kMaximumCodepoints - kPrefixCodepoints - 1;
  std::size_t prefix_end = 0;
  for (std::size_t index = 0; index < kPrefixCodepoints; ++index)
    prefix_end = next_utf8_boundary(label, prefix_end);
  std::size_t suffix_start = 0;
  for (std::size_t index = 0; index < count - kSuffixCodepoints; ++index)
    suffix_start = next_utf8_boundary(label, suffix_start);
  return std::string(label.substr(0, prefix_end)) + "…" +
      std::string(label.substr(suffix_start));
}

}  // namespace

struct AudioSourceMonitor::Impl {
  BarsChangedFn callback = nullptr;
  void* callback_data = nullptr;
  plainroot_audio_capture* capture = nullptr;
  std::vector<AudioSource> sources;
  AudioSpectrumProcessor spectrum_processor;
  std::mutex capture_mutex;
  std::atomic<std::uint64_t> source_generation{0};
  std::atomic<AudioHealth> connection_state{AudioHealth::connecting};
  std::jthread meter_thread;
  std::jthread source_thread;
  std::mutex source_request_mutex;
  std::condition_variable_any source_request_wake;
  std::optional<std::size_t> pending_source;

  bool connect_source_locked(std::size_t index) {
    if (index >= sources.size()) return false;
    connection_state.store(AudioHealth::connecting, std::memory_order_release);
    std::lock_guard lock(capture_mutex);
    source_generation.fetch_add(1, std::memory_order_release);
    spectrum_processor.reset();
    if (capture != nullptr) {
      plainroot_audio_capture_stop_v1(capture);
      plainroot_audio_capture_destroy_v1(capture);
      capture = nullptr;
    }
    const auto& source = sources[index];
    plainroot_audio_options_v1 options{};
    if (plainroot_audio_options_default_v1(&options) !=
        PLAINROOT_AUDIO_RESULT_OK) {
      connection_state.store(AudioHealth::disconnected,
                             std::memory_order_release);
      return false;
    }
    options.source_kind = source.sink_monitor
        ? PLAINROOT_AUDIO_SOURCE_OUTPUT_MONITOR_NODE
        : PLAINROOT_AUDIO_SOURCE_INPUT_NODE;
    options.source_node_name = source.node_name.c_str();
    options.spectrum_bins = AudioSourceMonitor::kBarCount;
    std::array<char, 512> error{};
    if (plainroot_audio_capture_create_v1(&options, &capture, error.data(),
                                        error.size()) !=
        PLAINROOT_AUDIO_RESULT_OK) {
      std::fprintf(stderr, "audio visualizer: unable to create capture: %s\n",
                   error.data());
      connection_state.store(AudioHealth::disconnected,
                             std::memory_order_release);
      return false;
    }
    if (plainroot_audio_capture_start_v1(capture, error.data(), error.size()) !=
        PLAINROOT_AUDIO_RESULT_OK) {
      std::fprintf(stderr, "audio visualizer: unable to start capture: %s\n",
                   error.data());
      plainroot_audio_capture_destroy_v1(capture);
      capture = nullptr;
      connection_state.store(AudioHealth::disconnected,
                             std::memory_order_release);
      return false;
    }
    connection_state.store(AudioHealth::waiting_for_stream,
                           std::memory_order_release);
    return true;
  }

  bool discover(std::string* error) {
    plainroot_audio_source_list* discovered = nullptr;
    std::array<char, 512> discovery_error{};
    const auto result = plainroot_audio_source_list_discover_v1(
        &discovered, discovery_error.data(), discovery_error.size());
    if (result != PLAINROOT_AUDIO_RESULT_OK) {
      if (error != nullptr)
        *error = discovery_error[0] != '\0'
            ? discovery_error.data()
            : "unable to enumerate PipeWire audio sources";
      return false;
    }

    const auto destroy_list = [](plainroot_audio_source_list* list) {
      plainroot_audio_source_list_destroy_v1(list);
    };
    const std::unique_ptr<plainroot_audio_source_list,
                          decltype(destroy_list)> list(discovered,
                                                       destroy_list);
    try {
      const std::uint32_t count =
          plainroot_audio_source_list_count_v1(list.get());
      sources.clear();
      sources.reserve(count);
      for (std::uint32_t index = 0; index < count; ++index) {
        plainroot_audio_source_info_v1 source_info{};
        source_info.struct_size = sizeof(source_info);
        if (plainroot_audio_source_list_get_v1(list.get(), index,
                                               &source_info) !=
                PLAINROOT_AUDIO_RESULT_OK ||
            source_info.node_name == nullptr ||
            source_info.display_name == nullptr) {
          if (error != nullptr)
            *error = "PipeWire returned an invalid audio source entry";
          sources.clear();
          return false;
        }
        AudioSource source;
        source.sink_monitor = source_info.kind ==
            PLAINROOT_AUDIO_SOURCE_OUTPUT_MONITOR_NODE;
        source.node_name = source_info.node_name;
        const char *label_format = source.sink_monitor
            ? _("Output monitor — {}") : _("Input — {}");
        source.label = compact_source_label(std::vformat(
            label_format, std::make_format_args(source_info.display_name)));
        sources.push_back(std::move(source));
      }
      std::sort(sources.begin(), sources.end(),
                [](const AudioSource& a, const AudioSource& b) {
                  if (a.sink_monitor != b.sink_monitor)
                    return a.sink_monitor;
                  return a.label < b.label;
                });
    } catch (const std::bad_alloc&) {
      sources.clear();
      if (error != nullptr) *error = "unable to allocate PipeWire source list";
      return false;
    } catch (const std::exception&) {
      sources.clear();
      if (error != nullptr) *error = "unable to read PipeWire source list";
      return false;
    }
    return true;
  }

  bool connect_source(std::size_t index) {
    return index < sources.size() && connect_source_locked(index);
  }

  bool queue_source_change(std::size_t index) {
    if (index >= sources.size()) return false;
    {
      std::lock_guard lock(source_request_mutex);
      pending_source = index;
    }
    source_request_wake.notify_one();
    return true;
  }

  bool start(BarsChangedFn changed, void* user_data, std::string* error) {
    callback = changed;
    callback_data = user_data;
    if (!spectrum_processor.initialize(error)) return false;
    if (!discover(error)) return false;
    if (sources.empty()) return true;
    source_thread = std::jthread([this](std::stop_token token) {
      std::unique_lock lock(source_request_mutex);
      while (!token.stop_requested()) {
        source_request_wake.wait(lock, token,
                                 [this] { return pending_source.has_value(); });
        if (token.stop_requested()) break;
        const std::size_t index = *pending_source;
        pending_source.reset();
        lock.unlock();
        (void)connect_source(index);
        lock.lock();
      }
    });
    meter_thread = std::jthread([this](std::stop_token token) {
      std::mutex wait_mutex;
      std::condition_variable_any wake;
      std::unique_lock lock(wait_mutex);
      std::array<double, AudioSourceMonitor::kBarCount> previous{};
      std::array<double, AudioSourceMonitor::kWaveformSampleCount>
          previous_waveform{};
      previous.fill(-1.0);
      auto previous_publish = std::chrono::steady_clock::now();
      auto previous_processor_update = std::chrono::steady_clock::time_point{};
      std::uint64_t audio_sequence = 0;
      std::uint64_t observed_generation = 0;
      std::array<float, PLAINROOT_AUDIO_WAVEFORM_FRAMES> waveform{};
      std::array<double, PLAINROOT_AUDIO_MAX_SPECTRUM_BINS * 2u> spectrum{};
      AudioHealth previous_health = AudioHealth::connecting;
      AudioHealthTracker health_tracker;
      while (!token.stop_requested()) {
        const auto generation = source_generation.load(std::memory_order_acquire);
        if (generation != observed_generation) {
          audio_sequence = 0;
          observed_generation = generation;
          previous_processor_update = {};
          health_tracker.reset();
        }
        const AudioHealth observed_connection =
            connection_state.load(std::memory_order_acquire);
        AudioHealth current_health = health_tracker.current();
        if (observed_connection == AudioHealth::connecting ||
            observed_connection == AudioHealth::disconnected) {
          current_health = health_tracker.update(
              observed_connection, false, false, false, 0,
              AudioHealthTracker::Clock::now());
        } else if (observed_connection == AudioHealth::waiting_for_stream &&
                   current_health == AudioHealth::connecting) {
          current_health = health_tracker.update(
              observed_connection, false, false, false, 0,
              AudioHealthTracker::Clock::now());
        }
        {
          std::lock_guard capture_lock(capture_mutex);
          if (capture != nullptr) {
            plainroot_audio_snapshot_v1 snapshot{};
            snapshot.struct_size = sizeof(snapshot);
            if (plainroot_audio_capture_read_v1(
                    capture, nullptr, 0, waveform.data(), waveform.size(), spectrum.data(),
                    spectrum.size(), &snapshot) == PLAINROOT_AUDIO_RESULT_OK) {
              const auto snapshot_time = AudioHealthTracker::Clock::now();
              current_health = health_tracker.update(
                  current_health, snapshot.is_streaming != 0,
                  snapshot.is_silent != 0, snapshot.has_underrun != 0,
                  snapshot.sequence, snapshot_time);
              if (snapshot.sequence != 0) {
                const bool new_audio_snapshot =
                    snapshot.sequence != audio_sequence;
                const double delta_seconds =
                    previous_processor_update ==
                            std::chrono::steady_clock::time_point{}
                        ? 0.0
                        : std::chrono::duration<double>(snapshot_time -
                                                        previous_processor_update)
                              .count();
                spectrum_processor.process_snapshot(
                    spectrum.data(), snapshot.spectrum_bins,
                    static_cast<int>(snapshot.spectrum_channels), waveform.data(),
                    snapshot.waveform_frames, delta_seconds,
                    new_audio_snapshot);
                previous_processor_update = snapshot_time;
                audio_sequence = snapshot.sequence;
              }
            }
          }
        }
        const auto current = spectrum_processor.snapshot();
        const auto current_waveform = spectrum_processor.waveform_snapshot();
        bool changed = false;
        for (size_t index = 0; index < current.size(); ++index) {
          changed = changed || std::abs(current[index] - previous[index]) > 0.002;
        }
        for (std::size_t index = 0; index < current_waveform.size(); ++index)
          changed = changed || std::abs(current_waveform[index] -
                                        previous_waveform[index]) > 0.01;
        const auto now = std::chrono::steady_clock::now();
        if (callback != nullptr && (changed || current_health != previous_health ||
            now - previous_publish >= std::chrono::milliseconds(500))) {
          callback(callback_data, current, current_waveform, current_health);
          previous = current;
          previous_waveform = current_waveform;
          previous_publish = now;
          previous_health = current_health;
        }
        wake.wait_for(lock, token, std::chrono::milliseconds(16),
                      [] { return false; });
      }
    });
    return true;
  }

  void stop() {
    if (source_thread.joinable()) {
      source_thread.request_stop();
      source_request_wake.notify_all();
      source_thread.join();
    }
    if (meter_thread.joinable()) {
      meter_thread.request_stop();
      meter_thread.join();
    }
    {
      std::lock_guard capture_lock(capture_mutex);
      if (capture != nullptr) {
        plainroot_audio_capture_stop_v1(capture);
        plainroot_audio_capture_destroy_v1(capture);
        capture = nullptr;
      }
    }
    callback = nullptr;
    callback_data = nullptr;
  }
};

AudioSourceMonitor::AudioSourceMonitor() : impl_(std::make_unique<Impl>()) {}
AudioSourceMonitor::~AudioSourceMonitor() { stop(); }

bool AudioSourceMonitor::start(plainroot_toolkit_application* application,
                               BarsChangedFn callback, void* user_data,
                               std::string* error) {
  return impl_ != nullptr && application != nullptr &&
      impl_->start(callback, user_data, error);
}

void AudioSourceMonitor::stop() {
  if (impl_ != nullptr) impl_->stop();
}

const std::vector<AudioSource>& AudioSourceMonitor::sources() const noexcept {
  static const std::vector<AudioSource> empty;
  return impl_ == nullptr ? empty : impl_->sources;
}

bool AudioSourceMonitor::select_source(std::size_t index) {
  return impl_ != nullptr && impl_->queue_source_change(index);
}

void AudioSourceMonitor::set_bar_count(uint32_t bar_count) noexcept {
  if (impl_ != nullptr) impl_->spectrum_processor.set_bar_count(bar_count);
}

}  // namespace visualizer_test
