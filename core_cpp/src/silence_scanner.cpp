#include "koral/silence_scanner.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>

namespace koral {

namespace {

float dbfs_to_linear(float dbfs) {
  return std::pow(10.0f, dbfs / 20.0f);
}

uint16_t read_le16(const uint8_t *p) {
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read_le32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

/* Lightweight chunked WAV PCM reader (supports 16-bit & 24-bit PCM offline without loading full file). */
void scan_wav_stream_chunks(const std::string &path,
                            SilenceStreamScanner &scanner,
                            const std::atomic<bool> &cancel_flag,
                            bool throttle) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs.is_open()) return;

  uint8_t header[44]{};
  ifs.read(reinterpret_cast<char *>(header), sizeof(header));
  if (ifs.gcount() < 44) return;
  if (header[0] != 'R' || header[1] != 'I' || header[2] != 'F' || header[3] != 'F') return;

  uint16_t audio_fmt = read_le16(header + 20);
  uint16_t raw_channels = read_le16(header + 22);
  uint32_t raw_sample_rate = read_le32(header + 24);
  uint16_t bits = read_le16(header + 34);
  if (audio_fmt != 1 || (bits != 16 && bits != 24)) return;
  if (raw_channels == 0 || raw_channels > 8) return;
  if (raw_sample_rate < 8000 || raw_sample_rate > 384000) return;

  uint16_t channels = raw_channels;
  uint32_t sample_rate = raw_sample_rate;
  const size_t bytes_per_sample = bits / 8;
  const size_t frame_bytes = static_cast<size_t>(channels) * bytes_per_sample;
  const size_t chunk_frames = std::clamp<size_t>(sample_rate / 20, 256, 32768); /* <= 786 KB buffer */
  std::vector<uint8_t> raw(chunk_frames * frame_bytes);
  std::vector<float> pcm(chunk_frames * channels);

  while (!cancel_flag.load(std::memory_order_relaxed) && ifs) {
    ifs.read(reinterpret_cast<char *>(raw.data()), static_cast<std::streamsize>(raw.size()));
    size_t got_bytes = static_cast<size_t>(ifs.gcount());
    size_t frames = got_bytes / frame_bytes;
    if (frames == 0) break;

    for (size_t i = 0; i < frames * channels; ++i) {
      const uint8_t *s = raw.data() + i * bytes_per_sample;
      if (bits == 16) {
        int16_t v = static_cast<int16_t>(read_le16(s));
        pcm[i] = static_cast<float>(v) / 32768.0f;
      } else {
        int32_t v = static_cast<int32_t>(s[0]) | (static_cast<int32_t>(s[1]) << 8) |
                    (static_cast<int32_t>(s[2]) << 16);
        if (v & 0x800000) v |= ~0xFFFFFF;
        pcm[i] = static_cast<float>(v) / 8388608.0f;
      }
    }
    scanner.feed_interleaved_f32(pcm.data(), frames);
    if (throttle) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
}

} // namespace

SilenceStreamScanner::SilenceStreamScanner(uint64_t track_id,
                                           uint32_t sample_rate,
                                           uint8_t channels,
                                           const SilenceScanConfig &cfg)
    : track_id_(track_id),
      sample_rate_(std::max<uint32_t>(8000, sample_rate)),
      channels_(std::max<uint8_t>(1, channels)),
      cfg_(cfg) {
  silence_amp_ = dbfs_to_linear(cfg_.silence_threshold_dbfs);
  tail_amp_ = dbfs_to_linear(cfg_.tail_threshold_dbfs);
  uint32_t safe_block_ms = std::max<uint32_t>(5, std::min<uint32_t>(50, cfg_.block_ms));
  block_frames_ = std::max<size_t>(1, (static_cast<size_t>(sample_rate_) * safe_block_ms) / 1000);
}

void SilenceStreamScanner::flush_block(float rms_amp, float /*peak_amp*/) {
  block_rms_.push_back(rms_amp);
  cur_block_frames_ = 0;
  cur_block_sq_sum_ = 0.0;
  cur_block_peak_ = 0.0f;
}

void SilenceStreamScanner::feed_interleaved_f32(const float *interleaved_pcm, size_t frame_count) {
  if (!interleaved_pcm || frame_count == 0) return;

  for (size_t f = 0; f < frame_count; ++f) {
    double frame_sq = 0.0;
    for (uint8_t c = 0; c < channels_; ++c) {
      float raw_s = interleaved_pcm[f * channels_ + c];
      float s = std::isfinite(raw_s) ? std::clamp(raw_s, -8.0f, 8.0f) : 0.0f;
      float a = std::fabs(s);
      if (a > cur_block_peak_) cur_block_peak_ = a;
      frame_sq += static_cast<double>(s) * static_cast<double>(s);
    }
    double mean_ch_sq = frame_sq / static_cast<double>(channels_);
    cur_block_sq_sum_ += mean_ch_sq;
    global_sq_sum_ += mean_ch_sq;
    cur_block_frames_++;
    total_frames_++;

    if (cur_block_frames_ >= block_frames_) {
      float rms = static_cast<float>(std::sqrt(cur_block_sq_sum_ / static_cast<double>(cur_block_frames_)));
      flush_block(rms, cur_block_peak_);
    }
  }
}

SilenceScanResult SilenceStreamScanner::finalize() {
  if (cur_block_frames_ > 0) {
    float rms = static_cast<float>(std::sqrt(cur_block_sq_sum_ / static_cast<double>(cur_block_frames_)));
    flush_block(rms, cur_block_peak_);
  }

  SilenceScanResult res;
  res.track_id = track_id_;
  if (total_frames_ == 0 || block_rms_.empty()) {
    return res;
  }

  const uint32_t block_ms = std::max<uint32_t>(5, std::min<uint32_t>(50, cfg_.block_ms));
  const size_t n = block_rms_.size();
  const size_t hyst = std::max<size_t>(1, cfg_.hysteresis_blocks);

  res.analyzed_duration_ms = (total_frames_ * 1000ULL) / static_cast<uint64_t>(sample_rate_);

  /* 1. Leading silence detection with hysteresis */
  size_t onset_idx = n;
  size_t consecutive = 0;
  for (size_t i = 0; i < n; ++i) {
    if (block_rms_[i] >= silence_amp_) {
      consecutive++;
      if (consecutive >= hyst) {
        onset_idx = i + 1 - hyst;
        break;
      }
    } else {
      consecutive = 0;
    }
  }

  if (onset_idx == n) {
    /* Entire track is silent */
    res.leading_silence_ms = static_cast<uint32_t>(res.analyzed_duration_ms);
    res.trailing_silence_ms = 0;
    res.integrated_lufs_est = -70.0f;
    res.valid = true;
    return res;
  }

  /* 2. Trailing silence detection from end backwards */
  size_t end_active_idx = onset_idx;
  consecutive = 0;
  for (size_t rev = 0; rev < n; ++rev) {
    size_t i = n - 1 - rev;
    if (block_rms_[i] >= silence_amp_) {
      consecutive++;
      if (consecutive >= hyst) {
        end_active_idx = i + hyst - 1;
        break;
      }
    } else {
      consecutive = 0;
    }
  }

  size_t trailing_blocks = (end_active_idx + 1 < n) ? (n - 1 - end_active_idx) : 0;
  res.leading_silence_ms = static_cast<uint32_t>(onset_idx * block_ms);
  res.trailing_silence_ms = static_cast<uint32_t>(trailing_blocks * block_ms);

  /* 3. Low-energy reverb tail & abrupt ending heuristic */
  size_t tail_blocks = 0;
  for (size_t i = end_active_idx; i > onset_idx; --i) {
    if (block_rms_[i] < tail_amp_) {
      tail_blocks++;
    } else {
      break;
    }
  }
  res.low_energy_tail_ms = static_cast<uint32_t>(tail_blocks * block_ms);
  res.has_reverb_tail = res.low_energy_tail_ms >= 900U;
  res.abrupt_ending = (trailing_blocks == 0 && tail_blocks < 4 && block_rms_[end_active_idx] > 0.12f);

  /* 4. Progressive intro heuristic (first 1.5s after onset below -22 dBFS) */
  size_t intro_window = std::min<size_t>(n, onset_idx + (1500U / block_ms));
  if (intro_window > onset_idx + 4) {
    double intro_sum = 0.0;
    for (size_t i = onset_idx; i < intro_window; ++i) {
      intro_sum += block_rms_[i];
    }
    double avg_intro = intro_sum / static_cast<double>(intro_window - onset_idx);
    res.progressive_intro = avg_intro < 0.08;
  }

  double mean_sq = global_sq_sum_ / static_cast<double>(total_frames_);
  double rms_global = std::sqrt(std::max(mean_sq, 1e-12));
  res.integrated_lufs_est = static_cast<float>(std::clamp(20.0 * std::log10(rms_global) - 0.7, -70.0, 0.0));
  res.valid = true;
  return res;
}

SilenceScanResult SilenceStreamScanner::scan_buffer(uint64_t track_id,
                                                    const float *interleaved_pcm,
                                                    size_t frame_count,
                                                    uint32_t sample_rate,
                                                    uint8_t channels,
                                                    const SilenceScanConfig &cfg) {
  SilenceStreamScanner scanner(track_id, sample_rate, channels, cfg);
  scanner.feed_interleaved_f32(interleaved_pcm, frame_count);
  return scanner.finalize();
}

void SilenceStreamScanner::apply_to_track(Track &track, const SilenceScanResult &res) {
  if (!res.valid) return;
  track.leading_silence_ms = res.leading_silence_ms;
  track.trailing_silence_ms = res.trailing_silence_ms;
  track.low_energy_tail_ms = res.low_energy_tail_ms;
  track.abrupt_ending = res.abrupt_ending;
  track.progressive_intro = res.progressive_intro;
  track.has_reverb_tail = res.has_reverb_tail;
  track.integrated_lufs = res.integrated_lufs_est;
  track.silence_scanned = true;
}

BackgroundSilenceScanner::BackgroundSilenceScanner(SilenceScanConfig cfg) : cfg_(cfg) {
  worker_ = std::thread([this]() { worker_loop(); });
}

BackgroundSilenceScanner::~BackgroundSilenceScanner() {
  stop();
}

void BackgroundSilenceScanner::set_completion_callback(CompletionCallback cb) {
  std::lock_guard<std::mutex> lock(mu_);
  on_complete_ = std::move(cb);
}

void BackgroundSilenceScanner::set_realtime_playback_active(bool active) {
  playback_active_.store(active, std::memory_order_relaxed);
}

void BackgroundSilenceScanner::enqueue(SilenceScanJob job) {
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (stop_requested_.load(std::memory_order_relaxed)) return;
    queue_.push_back(std::move(job));
  }
  cv_.notify_one();
}

void BackgroundSilenceScanner::wait_idle() {
  std::unique_lock<std::mutex> lock(mu_);
  idle_cv_.wait(lock, [this]() { return queue_.empty() && !busy_; });
}

void BackgroundSilenceScanner::stop() {
  bool expected = false;
  if (stop_requested_.compare_exchange_strong(expected, true)) {
    cv_.notify_all();
    if (worker_.joinable()) {
      worker_.join();
    }
  }
}

size_t BackgroundSilenceScanner::pending_count() const {
  std::lock_guard<std::mutex> lock(mu_);
  return queue_.size();
}

size_t BackgroundSilenceScanner::completed_count() const {
  std::lock_guard<std::mutex> lock(mu_);
  return results_.size();
}

std::vector<SilenceScanResult> BackgroundSilenceScanner::snapshot_results() const {
  std::lock_guard<std::mutex> lock(mu_);
  return results_;
}

void BackgroundSilenceScanner::worker_loop() {
  while (true) {
    SilenceScanJob job;
    {
      std::unique_lock<std::mutex> lock(mu_);
      cv_.wait(lock, [this]() {
        return stop_requested_.load(std::memory_order_relaxed) || !queue_.empty();
      });
      if (stop_requested_.load(std::memory_order_relaxed) && queue_.empty()) {
        busy_ = false;
        idle_cv_.notify_all();
        return;
      }
      job = std::move(queue_.front());
      queue_.pop_front();
      busy_ = true;
    }

    if (playback_active_.load(std::memory_order_relaxed) && cfg_.background_yield_ms > 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(cfg_.background_yield_ms));
    }

    SilenceStreamScanner scanner(job.track_id, job.sample_rate, job.channels, cfg_);
    if (job.custom_feeder) {
      job.custom_feeder(scanner, stop_requested_);
    } else if (!job.file_path.empty()) {
      scan_wav_stream_chunks(job.file_path,
                             scanner,
                             stop_requested_,
                             playback_active_.load(std::memory_order_relaxed));
    }

    SilenceScanResult res = scanner.finalize();

    CompletionCallback cb;
    {
      std::lock_guard<std::mutex> lock(mu_);
      if (res.valid) {
        results_.push_back(res);
      }
      cb = on_complete_;
      busy_ = false;
      if (queue_.empty()) {
        idle_cv_.notify_all();
      }
    }
    if (res.valid && cb) {
      cb(res);
    }
  }
}

} // namespace koral
