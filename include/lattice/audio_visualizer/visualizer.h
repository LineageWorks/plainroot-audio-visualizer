#ifndef LATTICE_AUDIO_VISUALIZER_H
#define LATTICE_AUDIO_VISUALIZER_H

#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef LATTICE_AUDIO_VISUALIZER_BUILD
#    define LATTICE_AUDIO_VISUALIZER_API __declspec(dllexport)
#  else
#    define LATTICE_AUDIO_VISUALIZER_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define LATTICE_AUDIO_VISUALIZER_API __attribute__((visibility("default")))
#else
#  define LATTICE_AUDIO_VISUALIZER_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define LATTICE_AUDIO_VISUALIZER_ABI_VERSION 1u
#define LATTICE_AUDIO_VISUALIZER_MAX_BARS 1024u

typedef struct lattice_audio_visualizer lattice_audio_visualizer;

typedef enum lattice_audio_visualizer_result_v1 {
  LATTICE_AUDIO_VISUALIZER_RESULT_OK = 0,
  LATTICE_AUDIO_VISUALIZER_RESULT_INVALID_ARGUMENT = 1,
  LATTICE_AUDIO_VISUALIZER_RESULT_BUFFER_TOO_SMALL = 2,
} lattice_audio_visualizer_result_v1;

typedef struct lattice_audio_visualizer_options_v1 {
  uint32_t struct_size;
  uint32_t bar_count;
  double display_exponent;
  double audio_level_fallback_threshold;
} lattice_audio_visualizer_options_v1;

/* Spectrum values are linear, channel-major, and normally normalized to
 * [0, 1]. The visualizer accepts borrowed data for the duration of process(). */
typedef struct lattice_audio_visualizer_frame_v1 {
  uint32_t struct_size;
  const double *spectrum;
  uint32_t spectrum_count;
  uint32_t spectrum_channels;
  double audio_level;
} lattice_audio_visualizer_frame_v1;

LATTICE_AUDIO_VISUALIZER_API uint32_t
lattice_audio_visualizer_abi_version(void);
LATTICE_AUDIO_VISUALIZER_API lattice_audio_visualizer_result_v1
lattice_audio_visualizer_options_default_v1(
    lattice_audio_visualizer_options_v1 *options);
LATTICE_AUDIO_VISUALIZER_API lattice_audio_visualizer *
lattice_audio_visualizer_create_v1(
    const lattice_audio_visualizer_options_v1 *options);
LATTICE_AUDIO_VISUALIZER_API void lattice_audio_visualizer_destroy(
    lattice_audio_visualizer *visualizer);
LATTICE_AUDIO_VISUALIZER_API lattice_audio_visualizer_result_v1
lattice_audio_visualizer_set_options_v1(
    lattice_audio_visualizer *visualizer,
    const lattice_audio_visualizer_options_v1 *options);
/* Produces one normalized [0, 1] value per configured bar. Channel bins are
 * averaged, frequency bins are grouped into complete bands, and each band's
 * peak is displayed with display_exponent. No audio capture or allocation is
 * performed during processing. On BUFFER_TOO_SMALL, required_bars is set.
 * Calls that read or change one visualizer handle must be externally
 * serialized. */
LATTICE_AUDIO_VISUALIZER_API lattice_audio_visualizer_result_v1
lattice_audio_visualizer_process_v1(
    const lattice_audio_visualizer *visualizer,
    const lattice_audio_visualizer_frame_v1 *frame, double *bars,
    uint32_t bars_capacity, uint32_t *required_bars);

#ifdef __cplusplus
}
#endif

#endif
