#include "phazor_ng.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
  phazor_bs2b_config_t cfg;
  uint32_t sample_rate;
  double a0_lo, b1_lo;
  double a0_hi, a1_hi, b1_hi;
  double l_lo, r_lo;
  double l_hi, r_hi;
  double l_in_prev, r_in_prev;
} phazor_bs2b_state_t;

static void bs2b_resolve_preset(phazor_bs2b_config_t *cfg) {
  switch (cfg->preset) {
    case PHAZOR_BS2B_DEFAULT:
      if (cfg->fcut_hz <= 0) cfg->fcut_hz = 700;
      if (cfg->feed_db10 <= 0) cfg->feed_db10 = 45;
      break;
    case PHAZOR_BS2B_CMOY:
      if (cfg->fcut_hz <= 0) cfg->fcut_hz = 700;
      if (cfg->feed_db10 <= 0) cfg->feed_db10 = 60;
      break;
    case PHAZOR_BS2B_JMEIER:
      if (cfg->fcut_hz <= 0) cfg->fcut_hz = 650;
      if (cfg->feed_db10 <= 0) cfg->feed_db10 = 95;
      break;
    case PHAZOR_BS2B_OFF:
    default:
      break;
  }
}

void phazor_bs2b_init(phazor_bs2b_state_t *st, uint32_t sample_rate) {
  memset(st, 0, sizeof(*st));
  st->sample_rate = sample_rate > 0 ? sample_rate : 44100;
  st->cfg.preset = PHAZOR_BS2B_OFF;
}

void phazor_bs2b_configure(phazor_bs2b_state_t *st,
                           const phazor_bs2b_config_t *cfg,
                           uint32_t sample_rate) {
  if (sample_rate > 0) st->sample_rate = sample_rate;
  st->cfg = *cfg;
  bs2b_resolve_preset(&st->cfg);

  if (st->cfg.preset == PHAZOR_BS2B_OFF) return;

  int fcut = st->cfg.fcut_hz;
  if (fcut < 300) fcut = 300;
  if (fcut > 2000) fcut = 2000;

  double feed_db = (double)st->cfg.feed_db10 / 10.0;
  if (feed_db < 1.0) feed_db = 1.0;
  if (feed_db > 15.0) feed_db = 15.0;

  double fc_lo = (double)fcut;
  double fc_hi = fc_lo * pow(10.0, (20.0 - feed_db) / 40.0);
  double sr = (double)st->sample_rate;

  double g_lo = pow(10.0, -feed_db / 20.0);
  double x_lo = exp(-2.0 * M_PI * fc_lo / sr);
  st->b1_lo = x_lo;
  st->a0_lo = g_lo * (1.0 - x_lo);

  double g_hi = 1.0 - g_lo;
  double x_hi = exp(-2.0 * M_PI * fc_hi / sr);
  st->b1_hi = x_hi;
  st->a0_hi = 1.0 - g_hi * (1.0 - x_hi);
  st->a1_hi = -x_hi;
}

void phazor_bs2b_process(phazor_bs2b_state_t *st,
                         float *interleaved,
                         size_t frames,
                         uint8_t channels) {
  if (st->cfg.preset == PHAZOR_BS2B_OFF || channels < 2) {
    return;
  }

  for (size_t f = 0; f < frames; ++f) {
    double l = (double)interleaved[f * channels + 0];
    double r = (double)interleaved[f * channels + 1];

    /* Low-pass crossfeed path + high-shelf direct path */
    st->l_lo = st->a0_lo * r + st->b1_lo * st->l_lo;
    st->r_lo = st->a0_lo * l + st->b1_lo * st->r_lo;

    double hi_l = st->a0_hi * l + st->a1_hi * st->l_in_prev + st->b1_hi * st->l_hi;
    double hi_r = st->a0_hi * r + st->a1_hi * st->r_in_prev + st->b1_hi * st->r_hi;
    st->l_in_prev = l;
    st->r_in_prev = r;
    st->l_hi = hi_l;
    st->r_hi = hi_r;

    interleaved[f * channels + 0] = (float)(hi_l + st->l_lo);
    interleaved[f * channels + 1] = (float)(hi_r + st->r_lo);
  }
}
