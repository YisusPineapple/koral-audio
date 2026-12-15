#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace koral {

enum class ReplayGainMode {
  Off,
  Track,
  Album,
  Auto
};

struct ReplayGainConfig {
  ReplayGainMode mode = ReplayGainMode::Track;
  float target_lufs = -18.0f;     /* ReplayGain 2.0 standard (-18.0 LUFS), -14/-16/-23 supported */
  float preamp_db = 0.0f;
  float fallback_gain_db = -3.0f;
  bool prevent_clipping = true;
  bool soft_limiter = true;
  bool compute_true_peak_4x = true;
};

struct LoudnessResult {
  float integrated_lufs = -70.0f;
  float replaygain_db = 0.0f;
  float sample_peak = 0.0f;
  float true_peak = 0.0f;
  float true_peak_dbtp = -70.0f;
};

class LoudnessAnalyzer {
public:
  static LoudnessResult analyze_track(const float *interleaved_pcm,
                                      size_t frame_count,
                                      uint32_t sample_rate,
                                      uint8_t channels,
                                      const ReplayGainConfig &cfg = ReplayGainConfig{});

  static LoudnessResult combine_album(const std::vector<LoudnessResult> &tracks,
                                      const ReplayGainConfig &cfg = ReplayGainConfig{});
};

} // namespace koral
