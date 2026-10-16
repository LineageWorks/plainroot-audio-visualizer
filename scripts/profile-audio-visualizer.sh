#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: scripts/profile-audio-visualizer.sh [--view NAME] [--duration SECONDS]

Launch the audio visualizer and sample its CPU, memory, and GPU use.

Options:
  --view NAME          bars, wave, wave-line, or spectrum-waves (default)
  --duration SECONDS   Stop after this many seconds (default: 30)
  --help               Show this help

The log is written to /tmp/plainroot-audio-visualizer-profile-<timestamp>.log.
EOF
}

view=spectrum-waves
duration=30
while (($#)); do
  case "$1" in
    --view)
      (($# >= 2)) || { usage >&2; exit 2; }
      view=$2
      shift 2
      ;;
    --duration)
      (($# >= 2)) || { usage >&2; exit 2; }
      duration=$2
      shift 2
      ;;
    --help|-h)
      usage
      exit 0
      ;;
    *)
      printf 'Unknown option: %s\n' "$1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

case "$view" in
  bars|wave|wave-line|spectrum-waves) ;;
  *) printf 'Unsupported view: %s\n' "$view" >&2; exit 2 ;;
esac
[[ "$duration" =~ ^[1-9][0-9]*$ ]] || {
  printf 'Duration must be a positive whole number of seconds.\n' >&2
  exit 2
}

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
visualizer_repo=$(cd -- "$script_dir/.." && pwd)
workspace_root=$(cd -- "$visualizer_repo/.." && pwd)
app="$workspace_root/build/plainroot-audio-visualizer-test/plainroot-audio-visualizer-test"
command -v pidstat >/dev/null || { printf 'pidstat is required (install sysstat).\n' >&2; exit 1; }
command -v nvtop >/dev/null || { printf 'nvtop is required.\n' >&2; exit 1; }
[[ -x "$app" ]] || { printf 'Build the audio visualizer test first: %s\n' "$app" >&2; exit 1; }

timestamp=$(date +%Y%m%d-%H%M%S)
log_file="${TMPDIR:-/tmp}/plainroot-audio-visualizer-profile-$timestamp.log"
app_pid=
sampler_pid=

cleanup() {
  if [[ -n "$sampler_pid" ]]; then
    kill "$sampler_pid" 2>/dev/null || true
    wait "$sampler_pid" 2>/dev/null || true
  fi
  if [[ -n "$app_pid" ]] && kill -0 "$app_pid" 2>/dev/null; then
    kill -TERM "$app_pid" 2>/dev/null || true
    wait "$app_pid" 2>/dev/null || true
  fi
}
trap cleanup EXIT INT TERM

{
  printf 'profile_started=%s\nview=%s\nduration_seconds=%s\n' \
    "$(date --iso-8601=seconds)" "$view" "$duration"
  printf 'host=%s\n' "$(hostname)"
} | tee "$log_file"

PLAINROOT_AUDIO_VISUALIZER_TEST_VIEW="$view" "$app" --debug \
  >>"$log_file" 2>&1 &
app_pid=$!
printf 'app_pid=%s\n' "$app_pid" | tee -a "$log_file"

(
  for ((second = 0; second < duration; ++second)); do
    printf '\n===== sample %s %s =====\n' "$second" "$(date --iso-8601=seconds)"
    pidstat -h -u -r -p "$app_pid" 1 1
    printf '\n--- nvtop ---\n'
    nvtop -s
  done
) 2>&1 | tee -a "$log_file" &
sampler_pid=$!

wait "$sampler_pid"
sampler_pid=
kill -TERM "$app_pid" 2>/dev/null || true
wait "$app_pid" 2>/dev/null || true
app_pid=

printf '\nprofile_finished=%s\nlog=%s\n' "$(date --iso-8601=seconds)" \
  "$log_file" | tee -a "$log_file"
