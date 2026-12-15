#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace koral {

struct WaveformData {
  uint32_t block_ms = 50; /* Matches 50ms RMS block window */
  std::vector<float> rms_blocks;
  float peak = 0.0f;

  std::vector<float> downsample(size_t target_bars) const;
};

class WaveformGenerator {
public:
  static WaveformData compute_rms(const float *interleaved_pcm,
                                  size_t frame_count,
                                  uint32_t sample_rate,
                                  uint8_t channels,
                                  uint32_t block_ms = 50);
};

} // namespace koral
