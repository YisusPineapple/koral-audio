#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "phazor_ng.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sched.h>
#endif

/* Internal declarations from sibling translation units */
typedef struct {
  double b0, b1, b2, a1, a2;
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

typedef struct {
  phazor_bs2b_config_t cfg;
  uint32_t sample_rate;
  double a0_lo, b1_lo;
  double a0_hi, a1_hi, b1_hi;
  double l_lo, r_lo;
  double l_hi, r_hi;
  double l_in_prev, r_in_prev;
} phazor_bs2b_state_t;

void phazor_eq_bank_init(phazor_eq_bank_t *bank, uint32_t sample_rate);
void phazor_eq_bank_configure(phazor_eq_bank_t *bank, const phazor_eq_config_t *cfg, uint32_t sample_rate);
void phazor_eq_bank_process(phazor_eq_bank_t *bank, float *interleaved, size_t frames, uint8_t channels);

void phazor_bs2b_init(phazor_bs2b_state_t *st, uint32_t sample_rate);
void phazor_bs2b_configure(phazor_bs2b_state_t *st, const phazor_bs2b_config_t *cfg, uint32_t sample_rate);
void phazor_bs2b_process(phazor_bs2b_state_t *st, float *interleaved, size_t frames, uint8_t channels);

void phazor_rg_apply(const phazor_rg_config_t *rg, float *interleaved, size_t frames, uint8_t channels);

#define PHAZOR_RING_FRAMES (48000 * 6)          /* 6 seconds for balanced desktop/mobile */
#define PHAZOR_RING_FRAMES_LOW_SPEC (48000 * 2) /* 2 seconds for weak/legacy devices (67% less RAM) */

typedef struct {
  float *data;
  size_t capacity_frames;
  size_t read_pos;
  size_t write_pos;
  size_t count;
  uint8_t channels;
  bool eos;
} phazor_ring_t;

struct phazor_ctx {
  phazor_config_t cfg;
  phazor_state_t state;
  phazor_eq_bank_t eq;
  phazor_bs2b_state_t bs2b;
  phazor_rg_config_t rg;

  phazor_ring_t primary;
  phazor_ring_t next_track;
  phazor_runtime_buffer_params_t buffer_params;

  bool crossfading;
  size_t crossfade_total_frames;
  size_t crossfade_elapsed_frames;

  size_t fade_total_frames;
  size_t fade_remaining_frames;

  size_t preroll_remaining_frames;

  float peak_levels[PHAZOR_MAX_CHANNELS];
  uint64_t frames_rendered;
};

static bool ring_init(phazor_ring_t *r, size_t capacity_frames, uint8_t channels) {
  if (channels == 0 || capacity_frames == 0 || capacity_frames > SIZE_MAX / (size_t)channels) {
    return false;
  }
  r->capacity_frames = capacity_frames;
  r->channels = channels;
  r->read_pos = 0;
  r->write_pos = 0;
  r->count = 0;
  r->eos = false;
  r->data = (float *)calloc(capacity_frames * (size_t)channels, sizeof(float));
  return r->data != NULL;
}

static void ring_free(phazor_ring_t *r) {
  free(r->data);
  r->data = NULL;
  r->capacity_frames = 0;
  r->read_pos = 0;
  r->write_pos = 0;
  r->count = 0;
  r->eos = false;
}

static void ring_clear(phazor_ring_t *r) {
  r->read_pos = 0;
  r->write_pos = 0;
  r->count = 0;
  r->eos = false;
}

static size_t ring_push(phazor_ring_t *r, const float *frames, size_t frame_count) {
  if (!r->data || frame_count == 0) return 0;
  size_t free_frames = r->capacity_frames - r->count;
  size_t to_write = frame_count < free_frames ? frame_count : free_frames;
  for (size_t i = 0; i < to_write; ++i) {
    size_t idx = ((r->write_pos + i) % r->capacity_frames) * r->channels;
    memcpy(&r->data[idx], &frames[i * r->channels], sizeof(float) * r->channels);
  }
  r->write_pos = (r->write_pos + to_write) % r->capacity_frames;
  r->count += to_write;
  return to_write;
}

static size_t ring_pop(phazor_ring_t *r, float *out, size_t frame_count) {
  if (!r->data || frame_count == 0) return 0;
  size_t to_read = frame_count < r->count ? frame_count : r->count;
  for (size_t i = 0; i < to_read; ++i) {
    size_t idx = ((r->read_pos + i) % r->capacity_frames) * r->channels;
    memcpy(&out[i * r->channels], &r->data[idx], sizeof(float) * r->channels);
  }
  r->read_pos = (r->read_pos + to_read) % r->capacity_frames;
  r->count -= to_read;
  return to_read;
}

void phazor_get_default_config(phazor_config_t *out_cfg) {
  memset(out_cfg, 0, sizeof(*out_cfg));
  out_cfg->sample_rate = 44100;
  out_cfg->device_sample_rate = 44100;
  out_cfg->channels = 2;
  out_cfg->source_format = PHAZOR_SAMPLE_F32;
  out_cfg->device_format = PHAZOR_SAMPLE_F32;
  out_cfg->backend = PHAZOR_BACKEND_AUTO;
  out_cfg->perf_mode = PHAZOR_PERF_BALANCED;
  out_cfg->target_bit_perfect = false;
  out_cfg->allow_direct_dsd = false;
  out_cfg->gapless_enabled = true;
  out_cfg->crossfade_ms = 0;
  out_cfg->crossfade_out_curve = PHAZOR_CURVE_EQUAL_POWER;
  out_cfg->crossfade_in_curve = PHAZOR_CURVE_EQUAL_POWER;
  out_cfg->crossfade_curve_power = 2.0f;
  out_cfg->fade_pause_ms = 120;
  out_cfg->preroll_silence_ms = 0;
  out_cfg->volume = 1.0f;
  out_cfg->speed = 1.0f;
  out_cfg->tempo = 1.0f;
}

phazor_ctx_t *phazor_create_with_profile(uint32_t sample_rate,
                                         uint8_t channels,
                                         phazor_backend_t backend,
                                         phazor_perf_mode_t perf_mode) {
  if (channels == 0 || channels > PHAZOR_MAX_CHANNELS) return NULL;
  if (sample_rate == 0) sample_rate = 44100;
  if (sample_rate < 8000) sample_rate = 8000;
  if (sample_rate > 384000) sample_rate = 384000;

  phazor_ctx_t *ctx = (phazor_ctx_t *)calloc(1, sizeof(phazor_ctx_t));
  if (!ctx) return NULL;

  phazor_get_default_config(&ctx->cfg);
  ctx->cfg.sample_rate = sample_rate;
  ctx->cfg.device_sample_rate = sample_rate;
  ctx->cfg.channels = channels;
  ctx->cfg.backend = backend;
  ctx->cfg.perf_mode = perf_mode;
  ctx->state = PHAZOR_STATE_STOPPED;

  phazor_eq_bank_init(&ctx->eq, sample_rate);
  phazor_bs2b_init(&ctx->bs2b, sample_rate);
  phazor_get_default_buffer_params(perf_mode, &ctx->buffer_params);

  size_t ring_cap = (size_t)(((uint64_t)sample_rate * ctx->buffer_params.ring_buffer_ms) / 1000ULL);
  if (ring_cap < 1024U) ring_cap = 1024U;
  if (!ring_init(&ctx->primary, ring_cap, channels) ||
      !ring_init(&ctx->next_track, ring_cap, channels)) {
    phazor_destroy(ctx);
    return NULL;
  }
  return ctx;
}

phazor_ctx_t *phazor_create(uint32_t sample_rate, uint8_t channels, phazor_backend_t backend) {
  return phazor_create_with_profile(sample_rate, channels, backend, PHAZOR_PERF_BALANCED);
}

void phazor_destroy(phazor_ctx_t *ctx) {
  if (!ctx) return;
  ring_free(&ctx->primary);
  ring_free(&ctx->next_track);
  free(ctx);
}

static float clamp_f(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

void phazor_set_config(phazor_ctx_t *ctx, const phazor_config_t *cfg) {
  if (!ctx || !cfg) return;
  ctx->cfg = *cfg;
  ctx->cfg.volume = clamp_f(ctx->cfg.volume, 0.0f, 1.0f);
  ctx->cfg.speed = clamp_f(ctx->cfg.speed, 0.10f, 3.00f);
  ctx->cfg.tempo = clamp_f(ctx->cfg.tempo, 0.25f, 3.00f);
  phazor_eq_bank_configure(&ctx->eq, &ctx->eq.cfg, ctx->cfg.sample_rate);
  phazor_bs2b_configure(&ctx->bs2b, &ctx->bs2b.cfg, ctx->cfg.sample_rate);
}

void phazor_get_config(const phazor_ctx_t *ctx, phazor_config_t *out_cfg) {
  if (ctx && out_cfg) *out_cfg = ctx->cfg;
}

void phazor_set_eq(phazor_ctx_t *ctx, const phazor_eq_config_t *eq) {
  if (!ctx || !eq) return;
  phazor_eq_bank_configure(&ctx->eq, eq, ctx->cfg.sample_rate);
}

void phazor_get_eq(const phazor_ctx_t *ctx, phazor_eq_config_t *out_eq) {
  if (ctx && out_eq) *out_eq = ctx->eq.cfg;
}

void phazor_set_bs2b(phazor_ctx_t *ctx, const phazor_bs2b_config_t *bs2b) {
  if (!ctx || !bs2b) return;
  phazor_bs2b_configure(&ctx->bs2b, bs2b, ctx->cfg.sample_rate);
}

void phazor_set_replaygain(phazor_ctx_t *ctx, const phazor_rg_config_t *rg) {
  if (!ctx || !rg) return;
  ctx->rg = *rg;
}

uint32_t phazor_diagnose_bitperfect(const phazor_ctx_t *ctx) {
  if (!ctx) return PHAZOR_BP_ERR_DEVICE_MISMATCH;
  uint32_t diag = PHAZOR_BP_OK;
  if (fabsf(ctx->cfg.volume - 1.0f) > 1e-4f) {
    diag |= PHAZOR_BP_ERR_VOLUME_NOT_UNITY;
  }
  if (ctx->eq.cfg.enabled) {
    diag |= PHAZOR_BP_ERR_EQ_ENABLED;
  }
  if (ctx->bs2b.cfg.preset != PHAZOR_BS2B_OFF) {
    diag |= PHAZOR_BP_ERR_BS2B_ENABLED;
  }
  if (ctx->rg.mode != PHAZOR_RG_OFF) {
    diag |= PHAZOR_BP_ERR_RG_ENABLED;
  }
  if (fabsf(ctx->cfg.speed - 1.0f) > 1e-4f || fabsf(ctx->cfg.tempo - 1.0f) > 1e-4f) {
    diag |= PHAZOR_BP_ERR_SPEED_OR_TEMPO;
  }
  if (ctx->cfg.crossfade_ms > 0) {
    diag |= PHAZOR_BP_ERR_CROSSFADE_ACTIVE;
  }
  if (ctx->cfg.sample_rate != ctx->cfg.device_sample_rate) {
    diag |= PHAZOR_BP_ERR_RESAMPLER_ACTIVE;
  }
  if (ctx->cfg.source_format != ctx->cfg.device_format) {
    diag |= PHAZOR_BP_ERR_DEVICE_MISMATCH;
  }
  return diag;
}

bool phazor_can_use_direct_dsd(const phazor_ctx_t *ctx) {
  if (!ctx) return false;
  if (!ctx->cfg.allow_direct_dsd) return false;
  if (ctx->cfg.source_format != PHAZOR_SAMPLE_DSD_U8) return false;
  if (ctx->cfg.device_format != PHAZOR_SAMPLE_DSD_U8) return false;
  if (ctx->cfg.backend != PHAZOR_BACKEND_PIPEWIRE && ctx->cfg.backend != PHAZOR_BACKEND_ALSA) {
    return false;
  }
  if (ctx->eq.cfg.enabled || ctx->bs2b.cfg.preset != PHAZOR_BS2B_OFF ||
      ctx->rg.mode != PHAZOR_RG_OFF || ctx->cfg.crossfade_ms > 0 ||
      fabsf(ctx->cfg.volume - 1.0f) > 1e-4f) {
    return false;
  }
  return true;
}

void phazor_play(phazor_ctx_t *ctx) {
  if (!ctx) return;
  if (ctx->state == PHAZOR_STATE_STOPPED && ctx->cfg.preroll_silence_ms > 0) {
    ctx->preroll_remaining_frames =
        (size_t)((uint64_t)ctx->cfg.sample_rate * ctx->cfg.preroll_silence_ms / 1000);
  }
  ctx->state = PHAZOR_STATE_PLAYING;
  ctx->fade_remaining_frames = 0;
}

void phazor_pause(phazor_ctx_t *ctx, bool smooth_fade) {
  if (!ctx) return;
  if (smooth_fade && ctx->cfg.fade_pause_ms > 0 && ctx->state == PHAZOR_STATE_PLAYING && !ctx->cfg.target_bit_perfect) {
    ctx->fade_total_frames =
        (size_t)((uint64_t)ctx->cfg.sample_rate * ctx->cfg.fade_pause_ms / 1000);
    ctx->fade_remaining_frames = ctx->fade_total_frames;
    ctx->state = PHAZOR_STATE_FADEOUT_PAUSE;
  } else {
    ctx->state = PHAZOR_STATE_PAUSED;
  }
}

void phazor_stop(phazor_ctx_t *ctx, bool smooth_fade) {
  if (!ctx) return;
  if (smooth_fade && ctx->cfg.fade_pause_ms > 0 && ctx->state == PHAZOR_STATE_PLAYING && !ctx->cfg.target_bit_perfect) {
    ctx->fade_total_frames =
        (size_t)((uint64_t)ctx->cfg.sample_rate * ctx->cfg.fade_pause_ms / 1000);
    ctx->fade_remaining_frames = ctx->fade_total_frames;
    ctx->state = PHAZOR_STATE_FADEOUT_STOP;
  } else {
    ctx->state = PHAZOR_STATE_STOPPED;
    ring_clear(&ctx->primary);
    ring_clear(&ctx->next_track);
    ctx->crossfading = false;
  }
}

phazor_state_t phazor_get_state(const phazor_ctx_t *ctx) {
  return ctx ? ctx->state : PHAZOR_STATE_STOPPED;
}

size_t phazor_push_primary_pcm(phazor_ctx_t *ctx, const float *interleaved_frames, size_t frame_count) {
  if (!ctx) return 0;
  return ring_push(&ctx->primary, interleaved_frames, frame_count);
}

size_t phazor_push_next_pcm(phazor_ctx_t *ctx, const float *interleaved_frames, size_t frame_count) {
  if (!ctx) return 0;
  return ring_push(&ctx->next_track, interleaved_frames, frame_count);
}

void phazor_mark_primary_eos(phazor_ctx_t *ctx, bool crossfade_into_next) {
  if (!ctx) return;
  ctx->primary.eos = true;
  if (crossfade_into_next && ctx->cfg.crossfade_ms > 0 && !ctx->cfg.target_bit_perfect &&
      !ctx->crossfading && ctx->next_track.count > 0) {
    uint32_t xf_ms = ctx->cfg.crossfade_ms;
    if (ctx->cfg.perf_mode == PHAZOR_PERF_LOW_SPEC && xf_ms > 4000U) {
      xf_ms = 4000U;
    }
    size_t xf_frames = (size_t)((uint64_t)ctx->cfg.sample_rate * xf_ms / 1000);
    if (xf_frames > ctx->primary.count) xf_frames = ctx->primary.count;
    if (xf_frames > 0) {
      ctx->crossfading = true;
      ctx->crossfade_total_frames = xf_frames;
      ctx->crossfade_elapsed_frames = 0;
    }
  }
}

static void promote_next_to_primary(phazor_ctx_t *ctx) {
  phazor_ring_t tmp = ctx->primary;
  ctx->primary = ctx->next_track;
  ctx->next_track = tmp;
  ring_clear(&ctx->next_track);
  ctx->crossfading = false;
  ctx->crossfade_elapsed_frames = 0;
  ctx->crossfade_total_frames = 0;
}

size_t phazor_render_frames(phazor_ctx_t *ctx, float *out_interleaved, size_t frame_count) {
  if (!ctx || !out_interleaved || frame_count == 0) return 0;
  uint8_t ch = ctx->cfg.channels;
  if (ch == 0 || ch > PHAZOR_MAX_CHANNELS || frame_count > SIZE_MAX / ((size_t)ch * sizeof(float))) {
    return 0;
  }
  memset(out_interleaved, 0, frame_count * (size_t)ch * sizeof(float));

  if (ctx->state == PHAZOR_STATE_STOPPED || ctx->state == PHAZOR_STATE_PAUSED) {
    return frame_count;
  }

  size_t offset = 0;
  if (ctx->preroll_remaining_frames > 0) {
    size_t silence = frame_count < ctx->preroll_remaining_frames ? frame_count : ctx->preroll_remaining_frames;
    ctx->preroll_remaining_frames -= silence;
    offset += silence;
  }

  while (offset < frame_count) {
    size_t needed = frame_count - offset;
    float *dst = &out_interleaved[offset * ch];

    if (ctx->crossfading) {
      size_t remain_xf = ctx->crossfade_total_frames - ctx->crossfade_elapsed_frames;
      size_t chunk = needed < remain_xf ? needed : remain_xf;
      if (chunk > ctx->primary.count) chunk = ctx->primary.count;
      if (chunk > ctx->next_track.count) chunk = ctx->next_track.count;

      if (chunk == 0) {
        promote_next_to_primary(ctx);
        continue;
      }

      float tmp_next[256 * PHAZOR_MAX_CHANNELS];
      if (chunk > 256) chunk = 256;
      ring_pop(&ctx->primary, dst, chunk);
      ring_pop(&ctx->next_track, tmp_next, chunk);

      for (size_t f = 0; f < chunk; ++f) {
        float t = (float)(ctx->crossfade_elapsed_frames + f) / (float)ctx->crossfade_total_frames;
        float gain_out = 1.0f;
        float gain_in = 0.0f;
        phazor_eval_transition_gains(
            ctx->cfg.crossfade_out_curve,
            ctx->cfg.crossfade_in_curve,
            t,
            ctx->cfg.crossfade_curve_power > 0.1f ? ctx->cfg.crossfade_curve_power : 2.0f,
            &gain_out,
            &gain_in);
        for (uint8_t c = 0; c < ch; ++c) {
          dst[f * ch + c] = dst[f * ch + c] * gain_out + tmp_next[f * ch + c] * gain_in;
        }
      }
      ctx->crossfade_elapsed_frames += chunk;
      offset += chunk;
      if (ctx->crossfade_elapsed_frames >= ctx->crossfade_total_frames) {
        promote_next_to_primary(ctx);
      }
    } else {
      size_t got = ring_pop(&ctx->primary, dst, needed);
      offset += got;
      if (got < needed) {
        if (ctx->primary.eos && ctx->cfg.gapless_enabled && ctx->next_track.count > 0) {
          promote_next_to_primary(ctx);
        } else {
          break;
        }
      }
    }
  }

  /* Apply DSP chain unless bit-perfect mode bypasses non-bit-exact stages */
  if (!ctx->cfg.target_bit_perfect) {
    phazor_rg_apply(&ctx->rg, out_interleaved, frame_count, ch);
    phazor_eq_bank_process(&ctx->eq, out_interleaved, frame_count, ch);
    phazor_bs2b_process(&ctx->bs2b, out_interleaved, frame_count, ch);

    float vol = ctx->cfg.volume;
    for (size_t f = 0; f < frame_count; ++f) {
      float fade_mul = 1.0f;
      if (ctx->state == PHAZOR_STATE_FADEOUT_PAUSE || ctx->state == PHAZOR_STATE_FADEOUT_STOP) {
        if (ctx->fade_remaining_frames > 0 && ctx->fade_total_frames > 0) {
          fade_mul = (float)ctx->fade_remaining_frames / (float)ctx->fade_total_frames;
          ctx->fade_remaining_frames--;
        } else {
          fade_mul = 0.0f;
        }
      }
      float gain = vol * fade_mul;
      for (uint8_t c = 0; c < ch; ++c) {
        out_interleaved[f * ch + c] *= gain;
      }
    }

    if ((ctx->state == PHAZOR_STATE_FADEOUT_PAUSE || ctx->state == PHAZOR_STATE_FADEOUT_STOP) &&
        ctx->fade_remaining_frames == 0) {
      if (ctx->state == PHAZOR_STATE_FADEOUT_PAUSE) {
        ctx->state = PHAZOR_STATE_PAUSED;
      } else {
        ctx->state = PHAZOR_STATE_STOPPED;
        ring_clear(&ctx->primary);
        ring_clear(&ctx->next_track);
      }
    }
  }

  for (uint8_t c = 0; c < ch; ++c) {
    ctx->peak_levels[c] = 0.0f;
  }
  for (size_t f = 0; f < frame_count; ++f) {
    for (uint8_t c = 0; c < ch; ++c) {
      float a = fabsf(out_interleaved[f * ch + c]);
      if (a > ctx->peak_levels[c]) ctx->peak_levels[c] = a;
    }
  }
  ctx->frames_rendered += frame_count;
  return frame_count;
}

void phazor_get_peak_levels(const phazor_ctx_t *ctx, float out_peaks[PHAZOR_MAX_CHANNELS]) {
  if (!ctx || !out_peaks) return;
  memcpy(out_peaks, ctx->peak_levels, sizeof(float) * PHAZOR_MAX_CHANNELS);
}

uint64_t phazor_get_frames_rendered(const phazor_ctx_t *ctx) {
  return ctx ? ctx->frames_rendered : 0;
}

size_t phazor_get_ring_capacity_frames(const phazor_ctx_t *ctx) {
  return ctx ? ctx->primary.capacity_frames : 0;
}

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static uint32_t normalize_power_of_two_u32(uint32_t v, uint32_t lo, uint32_t hi) {
  uint32_t c = clamp_u32(v, lo, hi);
  uint32_t p = lo;
  while (p * 2U <= c && p * 2U <= hi) {
    p *= 2U;
  }
  return p;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static uint32_t normalize_mmap_burst_frames(uint32_t frames) {
  static const uint32_t kAllowed[5] = {64U, 128U, 192U, 256U, 480U};
  if (frames == 0U) return 128U;
  uint32_t best = kAllowed[0];
  uint32_t best_diff = (frames > best) ? (frames - best) : (best - frames);
  for (size_t i = 1; i < 5; ++i) {
    uint32_t cand = kAllowed[i];
    uint32_t d = (frames > cand) ? (frames - cand) : (cand - frames);
    if (d < best_diff) {
      best = cand;
      best_diff = d;
    }
  }
  return best;
}

void phazor_get_default_buffer_params(phazor_perf_mode_t perf_mode, phazor_runtime_buffer_params_t *out_params) {
  if (!out_params) return;
  memset(out_params, 0, sizeof(*out_params));
  if (perf_mode == PHAZOR_PERF_LOW_SPEC) {
    out_params->ring_buffer_ms = 2000;
    out_params->audio_period_frames = 1024;
    out_params->period_count = 3;
    out_params->decode_chunk_frames = 1024;
    out_params->prealloc_pool_kb = 4096;
    out_params->lock_memory_mlock = false;
    out_params->flush_denormals_ftz = true;
    out_params->posix_sched_policy = PHAZOR_POSIX_OTHER;
    out_params->posix_rt_priority = 40;
    out_params->posix_nice_level = -12;
    out_params->cpu_core_affinity = PHAZOR_AFFINITY_AUTO;
    out_params->android_oboe_perf_mode = PHAZOR_OBOE_PERF_POWER_SAVING;
    out_params->android_oboe_sharing_mode = PHAZOR_OBOE_SHARING_SHARED;
    out_params->android_mmap_burst_frames = 256;
  } else {
    out_params->ring_buffer_ms = 6000;
    out_params->audio_period_frames = 512;
    out_params->period_count = 3;
    out_params->decode_chunk_frames = 2048;
    out_params->prealloc_pool_kb = 16384;
    out_params->lock_memory_mlock = false;
    out_params->flush_denormals_ftz = true;
    out_params->posix_sched_policy = PHAZOR_POSIX_RR;
    out_params->posix_rt_priority = 65;
    out_params->posix_nice_level = -15;
    out_params->cpu_core_affinity = PHAZOR_AFFINITY_PERF_CORES;
    out_params->android_oboe_perf_mode = PHAZOR_OBOE_PERF_LOW_LATENCY;
    out_params->android_oboe_sharing_mode = PHAZOR_OBOE_SHARING_SHARED;
    out_params->android_mmap_burst_frames = 128;
  }
}

static bool ring_resize_preserve(phazor_ring_t *r, size_t new_capacity_frames) {
  if (!r || new_capacity_frames == 0 || r->channels == 0) return false;
  if (new_capacity_frames > SIZE_MAX / (size_t)r->channels) return false;
  if (new_capacity_frames == r->capacity_frames && r->data != NULL) return true;

  phazor_ring_t next_ring;
  if (!ring_init(&next_ring, new_capacity_frames, r->channels)) {
    return false;
  }
  next_ring.eos = r->eos;

  size_t to_copy = r->count < new_capacity_frames ? r->count : new_capacity_frames;
  float chunk[256 * PHAZOR_MAX_CHANNELS];
  size_t copied = 0;
  while (copied < to_copy) {
    size_t step = to_copy - copied;
    if (step > 256) step = 256;
    size_t got = ring_pop(r, chunk, step);
    if (got == 0) break;
    ring_push(&next_ring, chunk, got);
    copied += got;
  }

  ring_free(r);
  *r = next_ring;
  return true;
}

bool phazor_reconfigure_buffers(phazor_ctx_t *ctx, const phazor_runtime_buffer_params_t *params) {
  if (!ctx || !params) return false;
  phazor_runtime_buffer_params_t clean;
  memset(&clean, 0, sizeof(clean));
  clean.ring_buffer_ms = clamp_u32(params->ring_buffer_ms, 1000U, 12000U);
  clean.audio_period_frames = normalize_power_of_two_u32(params->audio_period_frames, 128U, 2048U);
  clean.period_count = clamp_u32(params->period_count, 2U, 4U);
  clean.decode_chunk_frames = normalize_power_of_two_u32(params->decode_chunk_frames, 512U, 4096U);
  clean.prealloc_pool_kb = clamp_u32(params->prealloc_pool_kb, 1024U, 65536U);
  clean.lock_memory_mlock = params->lock_memory_mlock;
  clean.flush_denormals_ftz = params->flush_denormals_ftz;

  clean.posix_sched_policy =
      (params->posix_sched_policy >= PHAZOR_POSIX_OTHER && params->posix_sched_policy <= PHAZOR_POSIX_RR)
          ? params->posix_sched_policy
          : PHAZOR_POSIX_OTHER;
  clean.posix_rt_priority = clamp_i32(params->posix_rt_priority <= 0 ? 65 : params->posix_rt_priority, 1, 99);
  clean.posix_nice_level = clamp_i32(params->posix_nice_level, -20, 0);
  clean.cpu_core_affinity =
      (params->cpu_core_affinity >= PHAZOR_AFFINITY_AUTO && params->cpu_core_affinity <= PHAZOR_AFFINITY_ISOLATED)
          ? params->cpu_core_affinity
          : PHAZOR_AFFINITY_AUTO;
  clean.android_oboe_perf_mode =
      (params->android_oboe_perf_mode >= PHAZOR_OBOE_PERF_NONE &&
       params->android_oboe_perf_mode <= PHAZOR_OBOE_PERF_POWER_SAVING)
          ? params->android_oboe_perf_mode
          : PHAZOR_OBOE_PERF_LOW_LATENCY;
  clean.android_oboe_sharing_mode =
      (params->android_oboe_sharing_mode >= PHAZOR_OBOE_SHARING_SHARED &&
       params->android_oboe_sharing_mode <= PHAZOR_OBOE_SHARING_EXCLUSIVE)
          ? params->android_oboe_sharing_mode
          : PHAZOR_OBOE_SHARING_SHARED;
  clean.android_mmap_burst_frames = normalize_mmap_burst_frames(params->android_mmap_burst_frames);

  size_t target_frames = (size_t)(((uint64_t)ctx->cfg.sample_rate * clean.ring_buffer_ms) / 1000ULL);
  if (target_frames < (size_t)clean.audio_period_frames * (size_t)clean.period_count) {
    target_frames = (size_t)clean.audio_period_frames * (size_t)clean.period_count;
  }

  if (!ring_resize_preserve(&ctx->primary, target_frames)) return false;
  if (!ring_resize_preserve(&ctx->next_track, target_frames)) return false;
  ctx->buffer_params = clean;
  return true;
}

void phazor_get_buffer_params(const phazor_ctx_t *ctx, phazor_runtime_buffer_params_t *out_params) {
  if (ctx && out_params) *out_params = ctx->buffer_params;
}

size_t phazor_estimate_runtime_ram_bytes(const phazor_ctx_t *ctx) {
  if (!ctx) return 0;
  size_t ring_bytes = (ctx->primary.capacity_frames + ctx->next_track.capacity_frames) *
                      (size_t)ctx->primary.channels * sizeof(float);
  size_t dma_bytes = (size_t)ctx->buffer_params.audio_period_frames *
                     (size_t)ctx->buffer_params.period_count *
                     (size_t)ctx->cfg.channels * sizeof(float);
  size_t pool_bytes = (size_t)ctx->buffer_params.prealloc_pool_kb * 1024ULL;
  return sizeof(phazor_ctx_t) + ring_bytes + dma_bytes + pool_bytes;
}

uint32_t phazor_estimate_callback_deadline_us(const phazor_ctx_t *ctx) {
  if (!ctx || ctx->cfg.sample_rate == 0) return 0U;
  uint64_t us = ((uint64_t)ctx->buffer_params.audio_period_frames * 1000000ULL) / (uint64_t)ctx->cfg.sample_rate;
  return (uint32_t)(us > 0ULL ? us : 1ULL);
}

bool phazor_apply_posix_rt_priority(const phazor_runtime_buffer_params_t *params) {
  if (!params) return false;
#ifdef __linux__
  if (params->posix_sched_policy == PHAZOR_POSIX_OTHER) {
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    return sched_setscheduler(0, SCHED_OTHER, &sp) == 0;
  }
  int policy = (params->posix_sched_policy == PHAZOR_POSIX_FIFO) ? SCHED_FIFO : SCHED_RR;
  int pmin = sched_get_priority_min(policy);
  int pmax = sched_get_priority_max(policy);
  if (pmin < 0 || pmax < pmin) return false;
  int prio = clamp_i32(params->posix_rt_priority, pmin, pmax);
  struct sched_param sp;
  memset(&sp, 0, sizeof(sp));
  sp.sched_priority = prio;
  return sched_setscheduler(0, policy, &sp) == 0;
#else
  return params->posix_sched_policy == PHAZOR_POSIX_OTHER;
#endif
}

size_t phazor_downmix_to_stereo(const float *in_interleaved,
                                uint8_t in_channels,
                                size_t frame_count,
                                float *out_stereo_interleaved) {
  if (!in_interleaved || !out_stereo_interleaved || in_channels == 0 || frame_count == 0) {
    return 0;
  }
  const float kInvSqrt2 = 0.70710678f;
  for (size_t f = 0; f < frame_count; ++f) {
    const float *src = &in_interleaved[f * in_channels];
    float l = 0.0f;
    float r = 0.0f;
    if (in_channels == 1) {
      l = src[0];
      r = src[0];
    } else if (in_channels == 2) {
      l = src[0];
      r = src[1];
    } else {
      float fl = src[PHAZOR_CH_FL];
      float fr = src[PHAZOR_CH_FR];
      float fc = (in_channels > PHAZOR_CH_FC) ? src[PHAZOR_CH_FC] : 0.0f;
      float rl = (in_channels > PHAZOR_CH_RL) ? src[PHAZOR_CH_RL] : 0.0f;
      float rr = (in_channels > PHAZOR_CH_RR) ? src[PHAZOR_CH_RR] : 0.0f;
      float sl = (in_channels > PHAZOR_CH_SL) ? src[PHAZOR_CH_SL] : 0.0f;
      float sr = (in_channels > PHAZOR_CH_SR) ? src[PHAZOR_CH_SR] : 0.0f;
      /* ITU-R BS.775 downmix normalized to prevent clipping */
      l = (fl + kInvSqrt2 * fc + kInvSqrt2 * (rl + sl)) * 0.707f;
      r = (fr + kInvSqrt2 * fc + kInvSqrt2 * (rr + sr)) * 0.707f;
    }
    out_stereo_interleaved[f * 2 + 0] = clamp_f(l, -1.0f, 1.0f);
    out_stereo_interleaved[f * 2 + 1] = clamp_f(r, -1.0f, 1.0f);
  }
  return frame_count;
}

static float eval_single_fade_in(phazor_transition_curve_t curve, float u, float p) {
  switch (curve) {
    case PHAZOR_CURVE_LINEAR:
      return u;
    case PHAZOR_CURVE_S_CURVE:
      return 0.5f - 0.5f * cosf(3.14159265f * u);
    case PHAZOR_CURVE_EXPONENTIAL:
      return powf(u, p);
    case PHAZOR_CURVE_LOGARITHMIC:
      return 1.0f - powf(1.0f - u, p);
    case PHAZOR_CURVE_COSINE:
      return sinf(u * 1.57079632679f);
    case PHAZOR_CURVE_SMOOTHSTEP:
      return u * u * (3.0f - 2.0f * u);
    case PHAZOR_CURVE_EQUAL_POWER:
    default:
      return sinf(u * 1.57079632679f);
  }
}

static float eval_single_fade_out(phazor_transition_curve_t curve, float t, float p) {
  switch (curve) {
    case PHAZOR_CURVE_LINEAR:
      return 1.0f - t;
    case PHAZOR_CURVE_S_CURVE:
      return 0.5f + 0.5f * cosf(3.14159265f * t);
    case PHAZOR_CURVE_EXPONENTIAL:
      return powf(1.0f - t, p);
    case PHAZOR_CURVE_LOGARITHMIC:
      return 1.0f - powf(t, p);
    case PHAZOR_CURVE_COSINE:
      return cosf(t * 1.57079632679f);
    case PHAZOR_CURVE_SMOOTHSTEP: {
      float u = 1.0f - t;
      return u * u * (3.0f - 2.0f * u);
    }
    case PHAZOR_CURVE_EQUAL_POWER:
    default:
      return cosf(t * 1.57079632679f);
  }
}

void phazor_eval_transition_gains(phazor_transition_curve_t out_curve,
                                  phazor_transition_curve_t in_curve,
                                  float progress_0_1,
                                  float curve_power,
                                  float *out_gain,
                                  float *in_gain) {
  float t = clamp_f(progress_0_1, 0.0f, 1.0f);
  float p = clamp_f(curve_power, 0.5f, 4.0f);
  if (out_gain) *out_gain = clamp_f(eval_single_fade_out(out_curve, t, p), 0.0f, 1.0f);
  if (in_gain) *in_gain = clamp_f(eval_single_fade_in(in_curve, t, p), 0.0f, 1.0f);
}
