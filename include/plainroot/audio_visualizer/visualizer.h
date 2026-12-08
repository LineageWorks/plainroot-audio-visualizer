/**
 * @file
 * @brief Renderer-independent transformation of caller-provided audio data into display-ready snapshots.
 *
 * This API consumes snapshots supplied by the application. The host owns capture
 * and chooses how to render the transformed data.
 */

#ifndef PLAINROOT_AUDIO_VISUALIZER_H
#define PLAINROOT_AUDIO_VISUALIZER_H

#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_AUDIO_VISUALIZER_BUILD
#    define PLAINROOT_AUDIO_VISUALIZER_API __declspec(dllexport)
#  else
#    define PLAINROOT_AUDIO_VISUALIZER_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_AUDIO_VISUALIZER_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_AUDIO_VISUALIZER_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_AUDIO_VISUALIZER_ABI_VERSION 1u
#define PLAINROOT_AUDIO_VISUALIZER_MAX_BARS 1024u

typedef struct plainroot_audio_visualizer plainroot_audio_visualizer;

typedef enum plainroot_audio_visualizer_result_v1 {
  PLAINROOT_AUDIO_VISUALIZER_RESULT_OK = 0,
  PLAINROOT_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_AUDIO_VISUALIZER_RESULT_BUFFER_TOO_SMALL = 2,
  PLAINROOT_AUDIO_VISUALIZER_RESULT_OUT_OF_MEMORY = 3,
} plainroot_audio_visualizer_result_v1;

typedef struct plainroot_audio_visualizer_options_v1 {
  uint32_t struct_size;
  uint32_t bar_count;
  double display_exponent;
  double audio_level_fallback_threshold;
} plainroot_audio_visualizer_options_v1;

/** Additive stateful configuration. Version 1 entry points remain stateless.
 * Smoothing times are one-pole time constants in seconds; zero disables that
 * direction of smoothing. */
typedef struct plainroot_audio_visualizer_options_v2 {
  uint32_t struct_size;
  uint32_t bar_count;
  double display_exponent;
  double audio_level_fallback_threshold;
  double attack_seconds;
  double release_seconds;
} plainroot_audio_visualizer_options_v2;

/** Spectrum values are linear, channel-major, and normally normalized to
 * [0, 1]. The visualizer accepts borrowed data for the duration of process().
 * The audio-level fallback threshold is compared with raw grouped spectrum
 * levels before display_exponent is applied. */
typedef struct plainroot_audio_visualizer_frame_v1 {
  uint32_t struct_size;
  const double *spectrum;
  uint32_t spectrum_count;
  uint32_t spectrum_channels;
  double audio_level;
} plainroot_audio_visualizer_frame_v1;

typedef struct plainroot_audio_visualizer_frame_v2 {
  uint32_t struct_size;
  const double *spectrum;
  uint32_t spectrum_count;
  uint32_t spectrum_channels;
  double audio_level;
  double delta_seconds;
} plainroot_audio_visualizer_frame_v2;

PLAINROOT_AUDIO_VISUALIZER_API uint32_t
plainroot_audio_visualizer_abi_version(void);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_options_default_v1(
    plainroot_audio_visualizer_options_v1 *options);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_options_default_v2(
    plainroot_audio_visualizer_options_v2 *options);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer *
plainroot_audio_visualizer_create_v1(
    const plainroot_audio_visualizer_options_v1 *options);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer *
plainroot_audio_visualizer_create_v2(
    const plainroot_audio_visualizer_options_v2 *options);
PLAINROOT_AUDIO_VISUALIZER_API void plainroot_audio_visualizer_destroy(
    plainroot_audio_visualizer *visualizer);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_set_options_v1(
    plainroot_audio_visualizer *visualizer,
    const plainroot_audio_visualizer_options_v1 *options);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_set_options_v2(
    plainroot_audio_visualizer *visualizer,
    const plainroot_audio_visualizer_options_v2 *options);
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_reset_v2(
    plainroot_audio_visualizer *visualizer);
/** Produces one normalized [0, 1] value per configured bar. Channel bins are
 * averaged, frequency bins are grouped into complete bands, and each band's
 * peak is displayed with display_exponent. No audio capture or allocation is
 * performed during processing. On BUFFER_TOO_SMALL, required_bars is set.
 * Calls that read or change one visualizer handle must be externally
 * serialized. */
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_process_v1(
    const plainroot_audio_visualizer *visualizer,
    const plainroot_audio_visualizer_frame_v1 *frame, double *bars,
    uint32_t bars_capacity, uint32_t *required_bars);
/** Stateful variant of process_v1(). Calls that process, reset, or reconfigure a
 * handle must be externally serialized. The first successful frame initializes
 * the output directly; subsequent frames use delta_seconds for smoothing. */
PLAINROOT_AUDIO_VISUALIZER_API plainroot_audio_visualizer_result_v1
plainroot_audio_visualizer_process_v2(
    plainroot_audio_visualizer *visualizer,
    const plainroot_audio_visualizer_frame_v2 *frame, double *bars,
    uint32_t bars_capacity, uint32_t *required_bars);

#ifdef __cplusplus
}
#endif

#endif
