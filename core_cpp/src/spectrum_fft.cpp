#include "koral/spectrum_fft.hpp"
#include <algorithm>
#include <cmath>
#include <complex>

namespace koral {

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void radix2_fft(std::vector<std::complex<double>> &buf) {
  const size_t n = buf.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(buf[i], buf[j]);
  }
  for (size_t len = 2; len <= n; len <<= 1) {
    double ang = -2.0 * M_PI / static_cast<double>(len);
    std::complex<double> wlen(std::cos(ang), std::sin(ang));
    for (size_t i = 0; i < n; i += len) {
      std::complex<double> w(1.0, 0.0);
      for (size_t j = 0; j < len / 2; ++j) {
        auto u = buf[i + j];
        auto v = buf[i + j + len / 2] * w;
        buf[i + j] = u + v;
        buf[i + j + len / 2] = u - v;
        w *= wlen;
      }
    }
  }
}

SpectrumFrame SpectrumAnalyzer::compute_fft(const float *mono_samples,
                                            size_t fft_size,
                                            uint32_t sample_rate,
                                            size_t out_bars) {
  SpectrumFrame frame;
  if (!mono_samples || fft_size < 16 || (fft_size & (fft_size - 1)) != 0 || out_bars == 0) {
    return frame;
  }

  std::vector<std::complex<double>> buf(fft_size);
  for (size_t i = 0; i < fft_size; ++i) {
    double hann = 0.5 * (1.0 - std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(fft_size - 1)));
    buf[i] = std::complex<double>(static_cast<double>(mono_samples[i]) * hann, 0.0);
  }
  radix2_fft(buf);

  const size_t half = fft_size / 2;
  std::vector<double> mags(half, 0.0);
  double bass_sum = 0.0, mid_sum = 0.0, treble_sum = 0.0;
  size_t bass_cnt = 0, mid_cnt = 0, treble_cnt = 0;

  for (size_t k = 1; k < half; ++k) {
    double m = (2.0 * std::abs(buf[k])) / static_cast<double>(fft_size);
    mags[k] = std::min(1.0, m);
    double freq = (static_cast<double>(k) * static_cast<double>(sample_rate)) / static_cast<double>(fft_size);
    if (freq < 250.0) {
      bass_sum += mags[k];
      bass_cnt++;
    } else if (freq < 4000.0) {
      mid_sum += mags[k];
      mid_cnt++;
    } else {
      treble_sum += mags[k];
      treble_cnt++;
    }
  }

  frame.bass_energy = bass_cnt ? static_cast<float>(bass_sum / static_cast<double>(bass_cnt)) : 0.0f;
  frame.mid_energy = mid_cnt ? static_cast<float>(mid_sum / static_cast<double>(mid_cnt)) : 0.0f;
  frame.treble_energy = treble_cnt ? static_cast<float>(treble_sum / static_cast<double>(treble_cnt)) : 0.0f;

  frame.bins.resize(out_bars, 0.0f);
  for (size_t b = 0; b < out_bars; ++b) {
    size_t start = std::max<size_t>(1, (b * half) / out_bars);
    size_t end = std::max(start + 1, ((b + 1) * half) / out_bars);
    double peak = 0.0;
    for (size_t k = start; k < std::min(half, end); ++k) {
      if (mags[k] > peak) peak = mags[k];
    }
    frame.bins[b] = static_cast<float>(peak);
  }
  return frame;
}

} // namespace koral
