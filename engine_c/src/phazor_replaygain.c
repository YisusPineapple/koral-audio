#include "phazor_ng.h"
#include <math.h>
#include <stdint.h>

static float clamp_rg(float v, float lo, float hi) {
  if (!isfinite(v)) return 0.0f;
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

float phazor_rg_effective_linear_gain(const phazor_rg_config_t *rg) {
  if (!rg || rg->mode == PHAZOR_RG_OFF) {
    return 1.0f;
  }

  bool use_album = (rg->mode == PHAZOR_RG_ALBUM) ||
                   (rg->mode == PHAZOR_RG_AUTO && rg->is_album_context);
  float raw_gain_db = use_album ? rg->album_gain_db : rg->track_gain_db;
  float raw_peak = use_album ? rg->album_peak : rg->track_peak;

  /* Apply fallback gain whenever ReplayGain tags are absent */
  float gain_db = !rg->has_track_tags ? rg->fallback_gain_db : raw_gain_db;
  if (!rg->has_track_tags) {
    raw_peak = 1.0f;
  }

  /* Adjust relative to -18 LUFS reference if user selects -14/-16/-23 LUFS target */
  float target_offset = (rg->target_lufs < -5.0f && rg->target_lufs > -35.0f)
                            ? (rg->target_lufs - (-18.0f))
                            : 0.0f;

  float total_db = clamp_rg(gain_db + clamp_rg(rg->preamp_db, -18.0f, 18.0f) + target_offset, -30.0f, 24.0f);
  float lin = powf(10.0f, total_db / 20.0f);

  float peak = (isfinite(raw_peak) && raw_peak > 0.0f) ? raw_peak : 1.0f;
  if (rg->prevent_clipping && peak > 0.0f) {
    float max_safe = 0.99f / peak;
    if (lin > max_safe) {
      lin = max_safe;
    }
  }
  return clamp_rg(lin, 0.0f, 16.0f);
}

void phazor_rg_apply(const phazor_rg_config_t *rg,
                     float *interleaved,
                     size_t frames,
                     uint8_t channels) {
  if (!rg || !interleaved || rg->mode == PHAZOR_RG_OFF || channels == 0 || frames == 0) {
    return;
  }
  if (frames > SIZE_MAX / (size_t)channels) {
    return;
  }

  float lin = phazor_rg_effective_linear_gain(rg);
  size_t total = frames * (size_t)channels;
  for (size_t i = 0; i < total; ++i) {
    float raw = isfinite(interleaved[i]) ? interleaved[i] : 0.0f;
    float s = raw * lin;
    if (rg->soft_limiter) {
      /* Smooth soft-knee limiter above 0.95FS preventing harsh digital clipping */
      float abs_s = fabsf(s);
      if (abs_s > 0.95f) {
        float excess = abs_s - 0.95f;
        float compressed = 0.95f + 0.049f * tanhf(excess / 0.05f);
        s = (s < 0.0f) ? -compressed : compressed;
      }
    }
    interleaved[i] = s;
  }
}
