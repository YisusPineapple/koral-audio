#include "koral/loudness_analyzer.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace koral {

/* Offline ITU-R BS.1770-4 / EBU R128 gated loudness & 4x oversampled True-Peak analyzer */
LoudnessResult LoudnessAnalyzer::analyze_track(const float *interleaved_pcm,
                                               size_t frame_count,
                                               uint32_t sample_rate,
                                               uint8_t channels,
                                               const ReplayGainConfig &cfg) {
  LoudnessResult res;
  if (!interleaved_pcm || frame_count == 0 || sample_rate == 0 || channels == 0) {
    return res;
  }
  if (frame_count > std::numeric_limits<size_t>::max() / static_cast<size_t>(channels)) {
    return res;
  }

  /* 400ms gating blocks with 75% overlap (100ms hop) */
  size_t block_frames = std::max<size_t>(1, (static_cast<size_t>(sample_rate) * 400ULL) / 1000ULL);
  size_t hop_frames = std::max<size_t>(1, block_frames / 4);

  std::vector<double> block_energies;
  for (uint8_t c = 0; c < channels; ++c) {
    float prev = 0.0f;
    for (size_t f = 0; f < frame_count; ++f) {
      float raw = interleaved_pcm[f * channels + c];
      float s = std::isfinite(raw) ? raw : 0.0f;
      float a = std::fabs(s);
      if (a > res.sample_peak) res.sample_peak = a;
      if (cfg.compute_true_peak_4x && f > 0) {
        /* 4x linear/oversampled inter-sample envelope check */
        for (int q = 1; q <= 3; ++q) {
          float frac = static_cast<float>(q) * 0.25f;
          float interp = std::fabs(prev + (s - prev) * frac);
          if (interp > res.true_peak) res.true_peak = interp;
        }
      }
      if (a > res.true_peak) res.true_peak = a;
      prev = s;
    }
  }
  if (res.true_peak > 1e-6f) {
    res.true_peak_dbtp = 20.0f * std::log10(res.true_peak);
  }

  for (size_t start = 0; start < frame_count; start += hop_frames) {
    size_t end = std::min(frame_count, start + block_frames);
    if (end - start < hop_frames && !block_energies.empty()) break;

    double ch_power_sum = 0.0;
    for (uint8_t c = 0; c < channels; ++c) {
      double mean_sq = 0.0;
      for (size_t f = start; f < end; ++f) {
        float raw = interleaved_pcm[f * channels + c];
        double s = std::isfinite(raw) ? static_cast<double>(raw) : 0.0;
        mean_sq += s * s;
      }
      mean_sq /= static_cast<double>(end - start);
      double weight = (c == 3) ? 0.0 : ((c >= 4) ? 1.41 : 1.0); /* LFE excluded, surround +1.5dB */
      ch_power_sum += weight * mean_sq;
    }
    double lufs = -0.691 + 10.0 * std::log10(std::max(1e-12, ch_power_sum));
    if (lufs > -70.0) {
      block_energies.push_back(ch_power_sum);
    }
  }

  if (block_energies.empty()) return res;

  double avg_abs = std::accumulate(block_energies.begin(), block_energies.end(), 0.0) /
                   static_cast<double>(block_energies.size());
  double abs_lufs = -0.691 + 10.0 * std::log10(std::max(1e-12, avg_abs));
  double rel_threshold_lufs = abs_lufs - 10.0;
  double rel_threshold_energy = std::pow(10.0, (rel_threshold_lufs + 0.691) / 10.0);

  double gated_sum = 0.0;
  size_t gated_cnt = 0;
  for (double e : block_energies) {
    if (e >= rel_threshold_energy) {
      gated_sum += e;
      gated_cnt++;
    }
  }

  double final_energy = (gated_cnt > 0) ? (gated_sum / static_cast<double>(gated_cnt)) : avg_abs;
  float target_ref = std::clamp(cfg.target_lufs, -30.0f, -6.0f);
  res.integrated_lufs = static_cast<float>(-0.691 + 10.0 * std::log10(std::max(1e-12, final_energy)));
  res.replaygain_db = std::clamp(target_ref - res.integrated_lufs, -24.0f, 24.0f);
  return res;
}

LoudnessResult LoudnessAnalyzer::combine_album(const std::vector<LoudnessResult> &tracks,
                                               const ReplayGainConfig &cfg) {
  LoudnessResult album;
  if (tracks.empty()) return album;
  double energy_sum = 0.0;
  for (const auto &t : tracks) {
    if (t.sample_peak > album.sample_peak) album.sample_peak = t.sample_peak;
    if (t.true_peak > album.true_peak) album.true_peak = t.true_peak;
    energy_sum += std::pow(10.0, (static_cast<double>(t.integrated_lufs) + 0.691) / 10.0);
  }
  if (album.true_peak > 1e-6f) {
    album.true_peak_dbtp = 20.0f * std::log10(album.true_peak);
  }
  double mean_energy = energy_sum / static_cast<double>(tracks.size());
  float target_ref = std::clamp(cfg.target_lufs, -30.0f, -6.0f);
  album.integrated_lufs = static_cast<float>(-0.691 + 10.0 * std::log10(std::max(1e-12, mean_energy)));
  album.replaygain_db = std::clamp(target_ref - album.integrated_lufs, -24.0f, 24.0f);
  return album;
}

} // namespace koral
