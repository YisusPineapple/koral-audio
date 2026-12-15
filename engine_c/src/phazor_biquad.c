#include "phazor_ng.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const double PHAZOR_EQ_CENTER_FREQS[PHAZOR_EQ_BANDS] = {
    31.25, 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0
};

const double PHAZOR_EQ15_CENTER_FREQS[PHAZOR_EQ15_BANDS] = {
    25.0, 40.0, 63.0, 100.0, 160.0, 250.0, 400.0, 630.0, 1000.0, 1600.0, 2500.0, 4000.0, 6300.0, 10000.0, 16000.0
};

const double PHAZOR_EQ31_CENTER_FREQS[PHAZOR_EQ_MAX_BANDS] = {
    20.0, 25.0, 31.5, 40.0, 50.0, 63.0, 80.0, 100.0, 125.0, 160.0,
    200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0, 1000.0, 1250.0, 1600.0,
    2000.0, 2500.0, 3150.0, 4000.0, 5000.0, 6300.0, 8000.0, 10000.0, 12500.0, 16000.0, 20000.0
};

typedef struct {
  double b0, b1, b2;
  double a1, a2;
  double z1[PHAZOR_MAX_CHANNELS];
  double z2[PHAZOR_MAX_CHANNELS];
} phazor_biquad_band_t;

typedef struct {
  phazor_biquad_band_t bands[PHAZOR_EQ_MAX_BANDS];
  phazor_eq_config_t cfg;
  uint32_t sample_rate;
  double linear_headroom;
  double linear_preamp;
  int active_band_indices[PHAZOR_EQ_MAX_BANDS];
  int active_band_count;
} phazor_eq_bank_t;

static double clamp_val(double v, double lo, double hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

double phazor_eq_compute_headroom_db(const double band_gains_db[PHAZOR_EQ_BANDS]) {
  double max_boost = 0.0;
  for (int i = 0; i < PHAZOR_EQ_BANDS; ++i) {
    double g = clamp_val(band_gains_db[i], -12.0, 12.0);
    if (g > max_boost) {
      max_boost = g;
    }
  }
  return -max_boost;
}

static int normalize_band_count(int band_count) {
  if (band_count == PHAZOR_EQ_MAX_BANDS) return PHAZOR_EQ_MAX_BANDS;
  if (band_count == PHAZOR_EQ15_BANDS) return PHAZOR_EQ15_BANDS;
  return PHAZOR_EQ_BANDS;
}

static double default_freq_for(int n_bands, int idx) {
  if (n_bands == PHAZOR_EQ_MAX_BANDS && idx < PHAZOR_EQ_MAX_BANDS) return PHAZOR_EQ31_CENTER_FREQS[idx];
  if (n_bands == PHAZOR_EQ15_BANDS && idx < PHAZOR_EQ15_BANDS) return PHAZOR_EQ15_CENTER_FREQS[idx];
  if (idx < PHAZOR_EQ_BANDS) return PHAZOR_EQ_CENTER_FREQS[idx];
  return PHAZOR_EQ31_CENTER_FREQS[idx < PHAZOR_EQ_MAX_BANDS ? idx : PHAZOR_EQ_MAX_BANDS - 1];
}

void phazor_eq_get_default_config(phazor_eq_config_t *out_eq, int band_count) {
  if (!out_eq) return;
  memset(out_eq, 0, sizeof(*out_eq));
  int n_bands = normalize_band_count(band_count);
  out_eq->active_bands = n_bands;
  out_eq->auto_headroom = true;
  out_eq->preamp_db = 0.0;
  out_eq->stereo_width = 1.0f;
  out_eq->balance = 0.0f;
  double default_q = (n_bands == PHAZOR_EQ_MAX_BANDS) ? 4.318 : 1.41421356237;
  for (int i = 0; i < PHAZOR_EQ_MAX_BANDS; ++i) {
    out_eq->ext_freqs_hz[i] = default_freq_for(n_bands, i);
    out_eq->ext_q[i] = default_q;
    out_eq->ext_types[i] = PHAZOR_FILTER_PEAKING;
  }
}

static void design_parametric_biquad(phazor_biquad_band_t *b,
                                     phazor_filter_type_t type,
                                     double freq_hz,
                                     double sample_rate,
                                     double gain_db,
                                     double q) {
  if (sample_rate <= 0.0) sample_rate = 44100.0;
  if (freq_hz < 10.0) freq_hz = 10.0;
  if (freq_hz >= sample_rate * 0.48) freq_hz = sample_rate * 0.48;
  q = clamp_val(q, 0.3, 12.0);

  double A = pow(10.0, gain_db / 40.0);
  double w0 = 2.0 * M_PI * freq_hz / sample_rate;
  double cos_w0 = cos(w0);
  double sin_w0 = sin(w0);
  double alpha = sin_w0 / (2.0 * q);
  double two_sqrt_A_alpha = 2.0 * sqrt(A) * alpha;

  double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;

  switch (type) {
    case PHAZOR_FILTER_LOW_SHELF:
      b0 = A * ((A + 1.0) - (A - 1.0) * cos_w0 + two_sqrt_A_alpha);
      b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cos_w0);
      b2 = A * ((A + 1.0) - (A - 1.0) * cos_w0 - two_sqrt_A_alpha);
      a0 = (A + 1.0) + (A - 1.0) * cos_w0 + two_sqrt_A_alpha;
      a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cos_w0);
      a2 = (A + 1.0) + (A - 1.0) * cos_w0 - two_sqrt_A_alpha;
      break;
    case PHAZOR_FILTER_HIGH_SHELF:
      b0 = A * ((A + 1.0) + (A - 1.0) * cos_w0 + two_sqrt_A_alpha);
      b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cos_w0);
      b2 = A * ((A + 1.0) + (A - 1.0) * cos_w0 - two_sqrt_A_alpha);
      a0 = (A + 1.0) - (A - 1.0) * cos_w0 + two_sqrt_A_alpha;
      a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cos_w0);
      a2 = (A + 1.0) - (A - 1.0) * cos_w0 - two_sqrt_A_alpha;
      break;
    case PHAZOR_FILTER_LOW_PASS:
      b0 = (1.0 - cos_w0) * 0.5;
      b1 = 1.0 - cos_w0;
      b2 = (1.0 - cos_w0) * 0.5;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cos_w0;
      a2 = 1.0 - alpha;
      break;
    case PHAZOR_FILTER_HIGH_PASS:
      b0 = (1.0 + cos_w0) * 0.5;
      b1 = -(1.0 + cos_w0);
      b2 = (1.0 + cos_w0) * 0.5;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cos_w0;
      a2 = 1.0 - alpha;
      break;
    case PHAZOR_FILTER_PEAKING:
    default:
      b0 = 1.0 + alpha * A;
      b1 = -2.0 * cos_w0;
      b2 = 1.0 - alpha * A;
      a0 = 1.0 + alpha / A;
      a1 = -2.0 * cos_w0;
      a2 = 1.0 - alpha / A;
      break;
  }

  b->b0 = b0 / a0;
  b->b1 = b1 / a0;
  b->b2 = b2 / a0;
  b->a1 = a1 / a0;
  b->a2 = a2 / a0;
}

void phazor_eq_bank_init(phazor_eq_bank_t *bank, uint32_t sample_rate) {
  memset(bank, 0, sizeof(*bank));
  bank->sample_rate = sample_rate > 0 ? sample_rate : 44100;
  phazor_eq_get_default_config(&bank->cfg, PHAZOR_EQ_BANDS);
  bank->cfg.enabled = false;
  bank->linear_headroom = 1.0;
  bank->linear_preamp = 1.0;
  bank->active_band_count = 0;
  for (int i = 0; i < PHAZOR_EQ_MAX_BANDS; ++i) {
    design_parametric_biquad(&bank->bands[i], PHAZOR_FILTER_PEAKING,
                             bank->cfg.ext_freqs_hz[i],
                             (double)bank->sample_rate, 0.0, 1.41421356237);
  }
}

void phazor_eq_bank_configure(phazor_eq_bank_t *bank,
                              const phazor_eq_config_t *cfg,
                              uint32_t sample_rate) {
  if (sample_rate > 0) {
    bank->sample_rate = sample_rate;
  }
  bank->cfg.enabled = cfg->enabled;
  int n_bands = normalize_band_count(cfg->active_bands);
  bank->cfg.active_bands = n_bands;
  bank->cfg.auto_headroom = cfg->auto_headroom;
  bank->cfg.preamp_db = clamp_val(cfg->preamp_db, -12.0, 12.0);
  bank->cfg.stereo_width = (cfg->stereo_width <= 0.0f && cfg->active_bands == 0)
                               ? 1.0f
                               : (float)clamp_val(cfg->stereo_width, 0.0, 2.0);
  bank->cfg.balance = (float)clamp_val(cfg->balance, -1.0, 1.0);

  double max_boost = 0.0;
  bank->active_band_count = 0;

  for (int i = 0; i < PHAZOR_EQ_MAX_BANDS; ++i) {
    double g = 0.0;
    if (n_bands > PHAZOR_EQ_BANDS) {
      g = clamp_val(cfg->ext_gains_db[i], -12.0, 12.0);
    } else if (i < PHAZOR_EQ_BANDS) {
      g = clamp_val(cfg->band_gains_db[i], -12.0, 12.0);
      bank->cfg.band_gains_db[i] = g;
    }
    bank->cfg.ext_gains_db[i] = g;

    double freq = cfg->ext_freqs_hz[i] > 1.0 ? cfg->ext_freqs_hz[i] : default_freq_for(n_bands, i);
    double default_q = (n_bands == PHAZOR_EQ_MAX_BANDS) ? 4.318 : 1.41421356237;
    double q = cfg->ext_q[i] > 0.1 ? clamp_val(cfg->ext_q[i], 0.3, 12.0) : default_q;
    phazor_filter_type_t ftype = cfg->ext_types[i];

    bank->cfg.ext_freqs_hz[i] = freq;
    bank->cfg.ext_q[i] = q;
    bank->cfg.ext_types[i] = ftype;

    if (i < n_bands) {
      bool is_gain_filter =
          (ftype == PHAZOR_FILTER_PEAKING || ftype == PHAZOR_FILTER_LOW_SHELF || ftype == PHAZOR_FILTER_HIGH_SHELF);
      if (is_gain_filter && g > max_boost) {
        max_boost = g;
      }
      if (!is_gain_filter || fabs(g) >= 1e-4) {
        bank->active_band_indices[bank->active_band_count++] = i;
      }
    }

    design_parametric_biquad(&bank->bands[i], ftype, freq, (double)bank->sample_rate, g, q);
  }

  bank->cfg.headroom_db = (cfg->active_bands == 0 || cfg->auto_headroom) ? -max_boost : 0.0;
  bank->linear_headroom = pow(10.0, bank->cfg.headroom_db / 20.0);
  bank->linear_preamp = pow(10.0, bank->cfg.preamp_db / 20.0);
}

void phazor_eq_bank_process(phazor_eq_bank_t *bank,
                            float *interleaved,
                            size_t frames,
                            uint8_t channels) {
  if (!bank->cfg.enabled || channels == 0 || channels > PHAZOR_MAX_CHANNELS) {
    return;
  }

  double scale = bank->linear_headroom * bank->linear_preamp;
  int active_cnt = bank->active_band_count;

  /* 1. Preamp / Headroom scale */
  if (fabs(scale - 1.0) > 1e-6) {
    size_t total_samples = frames * (size_t)channels;
    float s_f = (float)scale;
    for (size_t i = 0; i < total_samples; ++i) {
      interleaved[i] *= s_f;
    }
  }

  /* 2. Cache-local per-(band, channel) biquad pass with denormal flush-to-zero (Penryn SSSE3 optimization) */
  for (int idx = 0; idx < active_cnt; ++idx) {
    phazor_biquad_band_t *flt = &bank->bands[bank->active_band_indices[idx]];
    const double b0 = flt->b0;
    const double b1 = flt->b1;
    const double b2 = flt->b2;
    const double a1 = flt->a1;
    const double a2 = flt->a2;

    for (uint8_t ch = 0; ch < channels; ++ch) {
      double z1 = flt->z1[ch];
      double z2 = flt->z2[ch];
      for (size_t f = 0; f < frames; ++f) {
        size_t pos = f * (size_t)channels + ch;
        double x = (double)interleaved[pos];
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        interleaved[pos] = (float)y;
      }
      /* Flush subnormal state to 0.0 to prevent microcode penalties on Pentium E5800 / older ARMv7 */
      if (fabs(z1) < 1e-18) z1 = 0.0;
      if (fabs(z2) < 1e-18) z2 = 0.0;
      flt->z1[ch] = z1;
      flt->z2[ch] = z2;
    }
  }

  /* 3. Mid-Side stereo width and L/R balance */
  if (channels == 2 && (fabsf(bank->cfg.stereo_width - 1.0f) > 1e-3f || fabsf(bank->cfg.balance) > 1e-3f)) {
    const float w = bank->cfg.stereo_width;
    const float bal = bank->cfg.balance;
    const float l_mul = (bal > 0.0f) ? (1.0f - bal) : 1.0f;
    const float r_mul = (bal < 0.0f) ? (1.0f + bal) : 1.0f;
    for (size_t f = 0; f < frames; ++f) {
      float l = interleaved[f * 2 + 0];
      float r = interleaved[f * 2 + 1];
      float mid = 0.5f * (l + r);
      float side = 0.5f * (l - r) * w;
      interleaved[f * 2 + 0] = (mid + side) * l_mul;
      interleaved[f * 2 + 1] = (mid - side) * r_mul;
    }
  }
}
