#include "koral/waveform.hpp"
#include <algorithm>
#include <cmath>

namespace koral {

std::vector<float> WaveformData::downsample(size_t target_bars) const {
  if (target_bars == 0 || rms_blocks.empty()) return {};
  std::vector<float> bars(target_bars, 0.0f);
  if (rms_blocks.size() <= target_bars) {
    for (size_t i = 0; i < target_bars; ++i) {
      size_t src = (i * rms_blocks.size()) / target_bars;
      bars[i] = rms_blocks[src];
    }
    return bars;
  }
  double step = static_cast<double>(rms_blocks.size()) / static_cast<double>(target_bars);
  for (size_t b = 0; b < target_bars; ++b) {
    size_t start = static_cast<size_t>(std::floor(b * step));
    size_t end = std::min(rms_blocks.size(), static_cast<size_t>(std::ceil((b + 1) * step)));
    float max_val = 0.0f;
    for (size_t i = start; i < end; ++i) {
      if (rms_blocks[i] > max_val) max_val = rms_blocks[i];
    }
    bars[b] = max_val;
  }
  return bars;
}

WaveformData WaveformGenerator::compute_rms(const float *interleaved_pcm,
                                            size_t frame_count,
                                            uint32_t sample_rate,
                                            uint8_t channels,
                                            uint32_t block_ms) {
  WaveformData out;
  out.block_ms = block_ms > 0 ? block_ms : 50;
  if (!interleaved_pcm || frame_count == 0 || sample_rate == 0 || channels == 0) {
    return out;
  }

  size_t frames_per_block = std::max<size_t>(
      1, (static_cast<size_t>(sample_rate) * out.block_ms) / 1000ULL);

  for (size_t start = 0; start < frame_count; start += frames_per_block) {
    size_t end = std::min(frame_count, start + frames_per_block);
    double sum_sq = 0.0;
    size_t samples = 0;
    for (size_t f = start; f < end; ++f) {
      for (uint8_t c = 0; c < channels; ++c) {
        float s = interleaved_pcm[f * channels + c];
        float a = std::fabs(s);
        if (a > out.peak) out.peak = a;
        sum_sq += static_cast<double>(s) * static_cast<double>(s);
        samples++;
      }
    }
    float rms = samples > 0 ? static_cast<float>(std::sqrt(sum_sq / static_cast<double>(samples))) : 0.0f;
    out.rms_blocks.push_back(std::min(1.0f, rms));
  }
  return out;
}

} // namespace koral
