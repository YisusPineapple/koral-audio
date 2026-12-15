#pragma once

#include "koral/track.hpp"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace koral {

struct SilenceScanConfig {
  float silence_threshold_dbfs = -54.0f;
  float tail_threshold_dbfs = -34.0f;
  uint32_t block_ms = 10;
  uint32_t hysteresis_blocks = 2;
  uint32_t background_yield_ms = 2;
};

struct SilenceScanResult {
  uint64_t track_id = 0;
  uint32_t leading_silence_ms = 0;
  uint32_t trailing_silence_ms = 0;
  uint32_t low_energy_tail_ms = 0;
  uint64_t analyzed_duration_ms = 0;
  bool abrupt_ending = false;
  bool progressive_intro = false;
  bool has_reverb_tail = false;
  float integrated_lufs_est = -14.0f;
  bool valid = false;
};

/* Incremental C++17 streaming silence detector: uses ~10ms block RMS windows without holding full-track PCM in RAM. */
class SilenceStreamScanner {
public:
  SilenceStreamScanner(uint64_t track_id,
                       uint32_t sample_rate,
                       uint8_t channels,
                       const SilenceScanConfig &cfg = SilenceScanConfig{});

  void feed_interleaved_f32(const float *interleaved_pcm, size_t frame_count);
  SilenceScanResult finalize();

  static SilenceScanResult scan_buffer(uint64_t track_id,
                                       const float *interleaved_pcm,
                                       size_t frame_count,
                                       uint32_t sample_rate,
                                       uint8_t channels,
                                       const SilenceScanConfig &cfg = SilenceScanConfig{});

  static void apply_to_track(Track &track, const SilenceScanResult &res);

private:
  void flush_block(float rms_amp, float peak_amp);

  uint64_t track_id_ = 0;
  uint32_t sample_rate_ = 44100;
  uint8_t channels_ = 2;
  SilenceScanConfig cfg_;

  float silence_amp_ = 0.002f;
  float tail_amp_ = 0.020f;
  size_t block_frames_ = 441;

  size_t cur_block_frames_ = 0;
  double cur_block_sq_sum_ = 0.0;
  float cur_block_peak_ = 0.0f;
  uint64_t total_frames_ = 0;

  std::vector<float> block_rms_;
  double global_sq_sum_ = 0.0;
};

struct SilenceScanJob {
  uint64_t track_id = 0;
  std::string file_path;
  uint32_t sample_rate = 44100;
  uint8_t channels = 2;
  /* Optional PCM chunk feeder; returns false to abort cleanly. If empty, scans WAV or fallback metadata. */
  std::function<void(SilenceStreamScanner &scanner, const std::atomic<bool> &cancel_flag)> custom_feeder;
};

/* Background low-priority C++17 worker that scans and registers leading/trailing silence without stalling real-time audio. */
class BackgroundSilenceScanner {
public:
  using CompletionCallback = std::function<void(const SilenceScanResult &)>;

  explicit BackgroundSilenceScanner(SilenceScanConfig cfg = SilenceScanConfig{});
  ~BackgroundSilenceScanner();

  BackgroundSilenceScanner(const BackgroundSilenceScanner &) = delete;
  BackgroundSilenceScanner &operator=(const BackgroundSilenceScanner &) = delete;

  void set_completion_callback(CompletionCallback cb);
  void set_realtime_playback_active(bool active);
  void enqueue(SilenceScanJob job);
  void wait_idle();
  void stop();

  size_t pending_count() const;
  size_t completed_count() const;
  std::vector<SilenceScanResult> snapshot_results() const;

private:
  void worker_loop();

  SilenceScanConfig cfg_;
  mutable std::mutex mu_;
  std::condition_variable cv_;
  std::condition_variable idle_cv_;
  std::deque<SilenceScanJob> queue_;
  std::vector<SilenceScanResult> results_;
  CompletionCallback on_complete_;

  std::atomic<bool> stop_requested_{false};
  std::atomic<bool> playback_active_{false};
  bool busy_ = false;
  std::thread worker_;
};

} // namespace koral
