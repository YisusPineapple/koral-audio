#include "koral/loudness_analyzer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>

namespace koral {

namespace {

constexpr double kPi = 3.14159265358979323846;

/*
 * 4x oversampled polyphase FIR filter bank (12 taps per phase, phases 1/4, 2/4, 3/4)
 * Kaiser-windowed sinc (beta = 6.0, cutoff = 0.95), normalized to DC gain = 1.0 per phase.
 * Phase 0 is the input sample itself (impulse). Zero-padded boundaries per BS.1770-4 Annex 2.
 */
constexpr size_t kFirTaps = 12;
constexpr size_t kFirHalf = (kFirTaps / 2) - 1; /* 5 */
constexpr std::array<std::array<double, kFirTaps>, 3> kFirPhases = {{
    {+0.0002696724, +0.0023708705, -0.0128418323, +0.0422782962, -0.1277690251, +0.8609379759,
     +0.3213947896, -0.1297300171, +0.0651305963, -0.0308775449, +0.0122304784, -0.0033942600},
    {-0.0032094606, +0.0120529246, -0.0330558078, +0.0774091372, -0.1781940088, +0.6249972153,
     +0.6249972153, -0.1781940088, +0.0774091372, -0.0330558078, +0.0120529246, -0.0032094606},
    {-0.0033942600, +0.0122304784, -0.0308775449, +0.0651305963, -0.1297300171, +0.3213947896,
     +0.8609379759, -0.1277690251, +0.0422782962, -0.0128418323, +0.0023708705, +0.0002696724},
}};

struct Biquad {
  double b0 = 1.0;
  double b1 = 0.0;
  double b2 = 0.0;
  double a1 = 0.0;
  double a2 = 0.0;
  double z1 = 0.0;
  double z2 = 0.0;

  double process(double x) {
    double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

/* ITU-R BS.1770-4 K-weighting pre-filter cascade (high-shelf + RLB high-pass). */
std::pair<Biquad, Biquad> make_k_weighting_filters(uint32_t sample_rate) {
  Biquad shelf;
  Biquad hp;
  if (sample_rate == 48000U) {
    /* Exact ITU-R BS.1770-4 Table 1 & Table 2 coefficients for 48 kHz */
    shelf.b0 = 1.53512485958697;
    shelf.b1 = -2.69169618940638;
    shelf.b2 = 1.19839281085285;
    shelf.a1 = -1.69065929318241;
    shelf.a2 = 0.73248077421585;

    hp.b0 = 1.0;
    hp.b1 = -2.0;
    hp.b2 = 1.0;
    hp.a1 = -1.99004745483398;
    hp.a2 = 0.99007225036621;
    return {shelf, hp};
  }

  const double fs = static_cast<double>(sample_rate);
  constexpr double f0_hs = 1681.974450955533;
  constexpr double g_hs = 3.999843853973347;
  constexpr double q_hs = 0.7071752369554196;
  if (fs > f0_hs * 2.2) {
    const double k = std::tan(kPi * f0_hs / fs);
    const double vh = std::pow(10.0, g_hs / 20.0);
    const double vb = std::pow(vh, 0.4996667741545416);
    const double a0 = 1.0 + k / q_hs + k * k;
    shelf.b0 = (vh + vb * k / q_hs + k * k) / a0;
    shelf.b1 = 2.0 * (k * k - vh) / a0;
    shelf.b2 = (vh - vb * k / q_hs + k * k) / a0;
    shelf.a1 = 2.0 * (k * k - 1.0) / a0;
    shelf.a2 = (1.0 - k / q_hs + k * k) / a0;
  }

  constexpr double f0_hp = 38.13547087602444;
  constexpr double q_hp = 0.5003270373238773;
  if (fs > f0_hp * 2.2) {
    const double k = std::tan(kPi * f0_hp / fs);
    const double a0 = 1.0 + k / q_hp + k * k;
    /* Unity high-frequency gain normalization matching BS.1770-4 Stage 2 */
    hp.b0 = 1.0;
    hp.b1 = -2.0;
    hp.b2 = 1.0;
    hp.a1 = 2.0 * (k * k - 1.0) / a0;
    hp.a2 = (1.0 - k / q_hp + k * k) / a0;
  }
  return {shelf, hp};
}

} // namespace

/* Offline ITU-R BS.1770-4 / EBU R128 K-weighted gated loudness & 4x polyphase FIR True-Peak analyzer */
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
  const size_t hop_frames = std::max<size_t>(1, (static_cast<size_t>(sample_rate) * 100ULL) / 1000ULL);
  const size_t block_frames = hop_frames * 4;
  const size_t num_hops = (frame_count + hop_frames - 1) / hop_frames;

  /* Per-hop weighted channel power sum across channels (single pass with continuous K-weighting) */
  std::vector<double> hop_power_sum(num_hops, 0.0);
  std::vector<size_t> hop_frame_count(num_hops, 0);

  for (uint8_t c = 0; c < channels; ++c) {
    auto [shelf, hp] = make_k_weighting_filters(sample_rate);
    const double weight = (c == 3) ? 0.0 : ((c >= 4) ? 1.41 : 1.0); /* LFE excluded, surround +1.5dB */

    for (size_t f = 0; f < frame_count; ++f) {
      const float raw = interleaved_pcm[f * channels + c];
      const float s = std::isfinite(raw) ? raw : 0.0f;
      const float a = std::fabs(s);
      if (a > res.sample_peak) res.sample_peak = a;
      if (a > res.true_peak) res.true_peak = a;

      if (cfg.compute_true_peak_4x) {
        /* 4x polyphase FIR interpolation between frame f and frame f + 1 (zero-padded edges) */
        for (size_t p = 0; p < kFirPhases.size(); ++p) {
          const auto &taps = kFirPhases[p];
          double acc = 0.0;
          for (size_t k = 0; k < kFirTaps; ++k) {
            const ptrdiff_t idx = static_cast<ptrdiff_t>(f) +
                                  static_cast<ptrdiff_t>(k) -
                                  static_cast<ptrdiff_t>(kFirHalf);
            if (idx >= 0 && static_cast<size_t>(idx) < frame_count) {
              const float tap_raw = interleaved_pcm[static_cast<size_t>(idx) * channels + c];
              if (std::isfinite(tap_raw)) {
                acc += static_cast<double>(tap_raw) * taps[k];
              }
            }
          }
          const float interp = static_cast<float>(std::fabs(acc));
          if (interp > res.true_peak) res.true_peak = interp;
        }
      }

      const double kw = hp.process(shelf.process(static_cast<double>(s)));
      const size_t h = f / hop_frames;
      hop_power_sum[h] += weight * kw * kw;
      if (c == 0) hop_frame_count[h]++;
    }
  }

  if (res.true_peak > 1e-6f) {
    res.true_peak_dbtp = 20.0f * std::log10(res.true_peak);
  }

  std::vector<double> block_energies;
  if (frame_count < block_frames) {
    double total_power = 0.0;
    size_t total_frames = 0;
    for (size_t h = 0; h < num_hops; ++h) {
      total_power += hop_power_sum[h];
      total_frames += hop_frame_count[h];
    }
    if (total_frames > 0) {
      const double mean_power = total_power / static_cast<double>(total_frames);
      const double lufs = -0.691 + 10.0 * std::log10(std::max(1e-12, mean_power));
      if (lufs > -70.0) block_energies.push_back(mean_power);
    }
  } else {
    for (size_t h = 0; h < num_hops; ++h) {
      double blk_power = 0.0;
      size_t blk_frames = 0;
      const size_t h_end = std::min(num_hops, h + 4);
      for (size_t j = h; j < h_end; ++j) {
        blk_power += hop_power_sum[j];
        blk_frames += hop_frame_count[j];
      }
      if (blk_frames < hop_frames && !block_energies.empty()) break;
      if (blk_frames == 0) continue;
      if (blk_frames < block_frames && !block_energies.empty()) break;
      const double mean_power = blk_power / static_cast<double>(blk_frames);
      const double lufs = -0.691 + 10.0 * std::log10(std::max(1e-12, mean_power));
      if (lufs > -70.0) {
        block_energies.push_back(mean_power);
      }
    }
  }

  if (block_energies.empty()) return res;

  const double avg_abs = std::accumulate(block_energies.begin(), block_energies.end(), 0.0) /
                         static_cast<double>(block_energies.size());
  const double abs_lufs = -0.691 + 10.0 * std::log10(std::max(1e-12, avg_abs));
  const double rel_threshold_lufs = abs_lufs - 10.0;
  const double rel_threshold_energy = std::pow(10.0, (rel_threshold_lufs + 0.691) / 10.0);

  double gated_sum = 0.0;
  size_t gated_cnt = 0;
  for (double e : block_energies) {
    if (e >= rel_threshold_energy) {
      gated_sum += e;
      gated_cnt++;
    }
  }

  const double final_energy = (gated_cnt > 0) ? (gated_sum / static_cast<double>(gated_cnt)) : avg_abs;
  const float target_ref = std::clamp(cfg.target_lufs, -30.0f, -6.0f);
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
  const double mean_energy = energy_sum / static_cast<double>(tracks.size());
  const float target_ref = std::clamp(cfg.target_lufs, -30.0f, -6.0f);
  album.integrated_lufs = static_cast<float>(-0.691 + 10.0 * std::log10(std::max(1e-12, mean_energy)));
  album.replaygain_db = std::clamp(target_ref - album.integrated_lufs, -24.0f, 24.0f);
  return album;
}

} // namespace koral
