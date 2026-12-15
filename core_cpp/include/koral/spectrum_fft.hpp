#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace koral {

struct SpectrumFrame {
  std::vector<float> bins; /* Normalized 0..1 linear magnitude per bin */
  float bass_energy = 0.0f;
  float mid_energy = 0.0f;
  float treble_energy = 0.0f;
};

class SpectrumAnalyzer {
public:
  static SpectrumFrame compute_fft(const float *mono_samples,
                                   size_t fft_size,
                                   uint32_t sample_rate,
                                   size_t out_bars = 32);
};

} // namespace koral
