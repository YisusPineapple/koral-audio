#ifndef PHAZOR_NG_H
#define PHAZOR_NG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PHAZOR_EQ_BANDS 10
#define PHAZOR_EQ15_BANDS 15
#define PHAZOR_EQ_MAX_BANDS 31
#define PHAZOR_MAX_CHANNELS 8

typedef enum {
  PHAZOR_STATE_STOPPED = 0,
  PHAZOR_STATE_PLAYING = 1,
  PHAZOR_STATE_PAUSED = 2,
  PHAZOR_STATE_FADEOUT_PAUSE = 3,
  PHAZOR_STATE_FADEOUT_STOP = 4
} phazor_state_t;

typedef enum {
  PHAZOR_SAMPLE_F32 = 0,
  PHAZOR_SAMPLE_S16 = 1,
  PHAZOR_SAMPLE_S24 = 2,
  PHAZOR_SAMPLE_S32 = 3,
  PHAZOR_SAMPLE_DSD_U8 = 4
} phazor_sample_format_t;

typedef enum {
  PHAZOR_BACKEND_AUTO = 0,
  PHAZOR_BACKEND_PIPEWIRE = 1,
  PHAZOR_BACKEND_ALSA = 2,
  PHAZOR_BACKEND_MINIAUDIO = 3,
  PHAZOR_BACKEND_OBOE = 4,
  PHAZOR_BACKEND_NULL_TEST = 5
} phazor_backend_t;

typedef enum {
  PHAZOR_CH_FL = 0,
  PHAZOR_CH_FR = 1,
  PHAZOR_CH_FC = 2,
  PHAZOR_CH_LFE = 3,
  PHAZOR_CH_RL = 4,
  PHAZOR_CH_RR = 5,
  PHAZOR_CH_SL = 6,
  PHAZOR_CH_SR = 7
} phazor_channel_role_t;

typedef enum {
  PHAZOR_RG_OFF = 0,
  PHAZOR_RG_TRACK = 1,
  PHAZOR_RG_ALBUM = 2,
  PHAZOR_RG_AUTO = 3
} phazor_rg_mode_t;

typedef enum {
  PHAZOR_BS2B_OFF = 0,
  PHAZOR_BS2B_DEFAULT = 1,
  PHAZOR_BS2B_CMOY = 2,
  PHAZOR_BS2B_JMEIER = 3
} phazor_bs2b_preset_t;

typedef enum {
  PHAZOR_PERF_BALANCED = 0,
  PHAZOR_PERF_LOW_SPEC = 1 /* Reduced 2s ring buffer, lighter memory footprint for weak Android/Linux hardware */
} phazor_perf_mode_t;

typedef enum {
  PHAZOR_BP_OK = 0,
  PHAZOR_BP_ERR_VOLUME_NOT_UNITY = 1 << 0,
  PHAZOR_BP_ERR_EQ_ENABLED = 1 << 1,
  PHAZOR_BP_ERR_BS2B_ENABLED = 1 << 2,
  PHAZOR_BP_ERR_RG_ENABLED = 1 << 3,
  PHAZOR_BP_ERR_SPEED_OR_TEMPO = 1 << 4,
  PHAZOR_BP_ERR_CROSSFADE_ACTIVE = 1 << 5,
  PHAZOR_BP_ERR_RESAMPLER_ACTIVE = 1 << 6,
  PHAZOR_BP_ERR_DEVICE_MISMATCH = 1 << 7
} phazor_bitperfect_diag_t;

typedef enum {
  PHAZOR_FILTER_PEAKING = 0,
  PHAZOR_FILTER_LOW_SHELF = 1,
  PHAZOR_FILTER_HIGH_SHELF = 2,
  PHAZOR_FILTER_LOW_PASS = 3,
  PHAZOR_FILTER_HIGH_PASS = 4
} phazor_filter_type_t;

typedef enum {
  PHAZOR_CURVE_EQUAL_POWER = 0,
  PHAZOR_CURVE_LINEAR = 1,
  PHAZOR_CURVE_S_CURVE = 2,
  PHAZOR_CURVE_EXPONENTIAL = 3,
  PHAZOR_CURVE_LOGARITHMIC = 4,
  PHAZOR_CURVE_COSINE = 5,
  PHAZOR_CURVE_SMOOTHSTEP = 6
} phazor_transition_curve_t;

typedef enum {
  PHAZOR_POSIX_OTHER = 0,
  PHAZOR_POSIX_FIFO = 1,
  PHAZOR_POSIX_RR = 2
} phazor_posix_sched_t;

typedef enum {
  PHAZOR_AFFINITY_AUTO = 0,
  PHAZOR_AFFINITY_PERF_CORES = 1,
  PHAZOR_AFFINITY_ISOLATED = 2
} phazor_cpu_affinity_t;

typedef enum {
  PHAZOR_OBOE_PERF_NONE = 0,
  PHAZOR_OBOE_PERF_LOW_LATENCY = 1,
  PHAZOR_OBOE_PERF_POWER_SAVING = 2
} phazor_oboe_perf_t;

typedef enum {
  PHAZOR_OBOE_SHARING_SHARED = 0,
  PHAZOR_OBOE_SHARING_EXCLUSIVE = 1
} phazor_oboe_sharing_t;

typedef struct {
  double band_gains_db[PHAZOR_EQ_BANDS]; /* Classic 10-band compatibility (-12 .. +12 dB) */
  bool enabled;
  double headroom_db;

  /* Professional 15-band / 31-band parametric extensions */
  int active_bands; /* 0 or 10 = 10-band, 15 = 15-band, 31 = 31-band 1/3-octave ISO */
  double ext_gains_db[PHAZOR_EQ_MAX_BANDS];
  double ext_freqs_hz[PHAZOR_EQ_MAX_BANDS];
  double ext_q[PHAZOR_EQ_MAX_BANDS];
  phazor_filter_type_t ext_types[PHAZOR_EQ_MAX_BANDS];
  double preamp_db;
  bool auto_headroom;
  float stereo_width; /* 0.0 (mono) .. 1.0 (normal) .. 2.0 (wide) */
  float balance;      /* -1.0 (left) .. 0.0 (center) .. +1.0 (right) */
} phazor_eq_config_t;

typedef struct {
  phazor_rg_mode_t mode;
  float track_gain_db;
  float track_peak;
  float album_gain_db;
  float album_peak;
  float preamp_db;
  float fallback_gain_db;
  float target_lufs;
  bool is_album_context;
  bool has_track_tags;
  bool prevent_clipping;
  bool soft_limiter;
} phazor_rg_config_t;

typedef struct {
  phazor_bs2b_preset_t preset;
  int fcut_hz;
  int feed_db10; /* tenths of dB, e.g. 45 = 4.5 dB */
} phazor_bs2b_config_t;

typedef struct {
  uint32_t sample_rate;
  uint32_t device_sample_rate;
  uint8_t channels;
  phazor_sample_format_t source_format;
  phazor_sample_format_t device_format;
  phazor_backend_t backend;
  phazor_perf_mode_t perf_mode;
  bool target_bit_perfect;
  bool allow_direct_dsd;
  bool gapless_enabled;
  uint32_t crossfade_ms;
  phazor_transition_curve_t crossfade_out_curve;
  phazor_transition_curve_t crossfade_in_curve;
  float crossfade_curve_power;
  uint32_t fade_pause_ms;
  uint32_t preroll_silence_ms;
  float volume;       /* 0.0 .. 1.0 */
  float speed;        /* 0.10 .. 3.00 (affects pitch) */
  float tempo;        /* 0.25 .. 3.00 (pitch-preserving target) */
} phazor_config_t;

typedef struct {
  uint32_t ring_buffer_ms;        /* 1000 .. 12000 ms (reallocated dynamically at runtime) */
  uint32_t audio_period_frames;   /* 128, 256, 512, 1024, 2048 */
  uint32_t period_count;          /* 2 .. 4 device buffers */
  uint32_t decode_chunk_frames;   /* 512 .. 4096 frames per decode push */
  uint32_t prealloc_pool_kb;      /* 1024 .. 65536 KB cover/tag/scratch ceiling */
  bool lock_memory_mlock;         /* pin ring buffers to prevent paging */
  bool flush_denormals_ftz;       /* enable FTZ/DAZ denormal flush on older CPUs */
  /* POSIX Real-Time Thread & Android NDK Oboe/AAudio calibration */
  phazor_posix_sched_t posix_sched_policy;
  int32_t posix_rt_priority;      /* 1 .. 99 (applicable for FIFO/RR) */
  int32_t posix_nice_level;       /* -20 .. 0 (decode thread niceness) */
  phazor_cpu_affinity_t cpu_core_affinity;
  phazor_oboe_perf_t android_oboe_perf_mode;
  phazor_oboe_sharing_t android_oboe_sharing_mode;
  uint32_t android_mmap_burst_frames; /* 64, 128, 192, 256, 480 */
} phazor_runtime_buffer_params_t;

typedef struct phazor_ctx phazor_ctx_t;

/* Lifecycle */
phazor_ctx_t *phazor_create(uint32_t sample_rate, uint8_t channels, phazor_backend_t backend);
void phazor_destroy(phazor_ctx_t *ctx);

/* Configuration */
void phazor_get_default_config(phazor_config_t *out_cfg);
void phazor_set_config(phazor_ctx_t *ctx, const phazor_config_t *cfg);
void phazor_get_config(const phazor_ctx_t *ctx, phazor_config_t *out_cfg);

/* DSP Controls */
extern const double PHAZOR_EQ_CENTER_FREQS[PHAZOR_EQ_BANDS];
extern const double PHAZOR_EQ15_CENTER_FREQS[PHAZOR_EQ15_BANDS];
extern const double PHAZOR_EQ31_CENTER_FREQS[PHAZOR_EQ_MAX_BANDS];
void phazor_eq_get_default_config(phazor_eq_config_t *out_eq, int band_count);
void phazor_set_eq(phazor_ctx_t *ctx, const phazor_eq_config_t *eq);
void phazor_get_eq(const phazor_ctx_t *ctx, phazor_eq_config_t *out_eq);
double phazor_eq_compute_headroom_db(const double band_gains_db[PHAZOR_EQ_BANDS]);

void phazor_set_bs2b(phazor_ctx_t *ctx, const phazor_bs2b_config_t *bs2b);
void phazor_set_replaygain(phazor_ctx_t *ctx, const phazor_rg_config_t *rg);
float phazor_rg_effective_linear_gain(const phazor_rg_config_t *rg);

/* Bit-perfect & DSD diagnostics */
uint32_t phazor_diagnose_bitperfect(const phazor_ctx_t *ctx);
bool phazor_can_use_direct_dsd(const phazor_ctx_t *ctx);

/*
 * Thread model:
 * - SPSC rings (primary and next_track): at most one producer thread may call
 *   phazor_push_primary_pcm, phazor_push_next_pcm, and phazor_mark_primary_eos;
 *   at most one consumer (audio) thread may call phazor_render_frames.
 *   read_pos, write_pos, and eos use C11 atomics (acquire/release); no mutex,
 *   malloc, or I/O occurs in push or render paths.
 * - ctx->state and ctx->frames_rendered are atomic.
 * - phazor_reconfigure_buffers requires PHAZOR_STATE_STOPPED (returns false
 *   otherwise) and must not run concurrently with push, render, or destroy.
 * - phazor_stop(ctx, false) clears the rings and must not race with active
 *   push or render calls.
 * - phazor_set_config, phazor_set_eq, phazor_set_bs2b, phazor_set_replaygain,
 *   and phazor_mark_primary_eos(..., crossfade_into_next=true) are not yet
 *   lock-free double-buffered; synchronize externally or call while stopped.
 * - Gapless/crossfade promotion swaps primary and next_track on the consumer
 *   thread; ensure no concurrent push to next_track during promotion.
 */
/* Playback & Ring Buffer Control */
void phazor_play(phazor_ctx_t *ctx);
void phazor_pause(phazor_ctx_t *ctx, bool smooth_fade);
void phazor_stop(phazor_ctx_t *ctx, bool smooth_fade);
phazor_state_t phazor_get_state(const phazor_ctx_t *ctx);

/* Push decoded interleaved float32 PCM frames for current or next (gapless/crossfade) stream */
size_t phazor_push_primary_pcm(phazor_ctx_t *ctx, const float *interleaved_frames, size_t frame_count);
size_t phazor_push_next_pcm(phazor_ctx_t *ctx, const float *interleaved_frames, size_t frame_count);
void phazor_mark_primary_eos(phazor_ctx_t *ctx, bool crossfade_into_next);
void phazor_eval_transition_gains(phazor_transition_curve_t out_curve,
                                  phazor_transition_curve_t in_curve,
                                  float progress_0_1,
                                  float curve_power,
                                  float *out_gain,
                                  float *in_gain);

/* Audio device pull callback (renders processed stereo/multichannel f32 frames) */
size_t phazor_render_frames(phazor_ctx_t *ctx, float *out_interleaved, size_t frame_count);

/* Zero-alloc ITU-R BS.775 downmix for 3..8ch streams (Opus multichannel, EAC3, AC4, DTS, MKV/MP4) */
size_t phazor_downmix_to_stereo(const float *in_interleaved,
                                uint8_t in_channels,
                                size_t frame_count,
                                float *out_stereo_interleaved);

/* Lifecycle with explicit performance profile */
phazor_ctx_t *phazor_create_with_profile(uint32_t sample_rate,
                                         uint8_t channels,
                                         phazor_backend_t backend,
                                         phazor_perf_mode_t perf_mode);

/* Runtime Memory & Buffer Parameter Tuning (C17/C++20 live reconfiguration) */
void phazor_get_default_buffer_params(phazor_perf_mode_t perf_mode, phazor_runtime_buffer_params_t *out_params);
/* Returns false if ctx is not in PHAZOR_STATE_STOPPED. */
bool phazor_reconfigure_buffers(phazor_ctx_t *ctx, const phazor_runtime_buffer_params_t *params);
void phazor_get_buffer_params(const phazor_ctx_t *ctx, phazor_runtime_buffer_params_t *out_params);
size_t phazor_estimate_runtime_ram_bytes(const phazor_ctx_t *ctx);
uint32_t phazor_estimate_callback_deadline_us(const phazor_ctx_t *ctx);
bool phazor_apply_posix_rt_priority(const phazor_runtime_buffer_params_t *params);

/* Metering */
void phazor_get_peak_levels(const phazor_ctx_t *ctx, float out_peaks[PHAZOR_MAX_CHANNELS]);
uint64_t phazor_get_frames_rendered(const phazor_ctx_t *ctx);
size_t phazor_get_ring_capacity_frames(const phazor_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* PHAZOR_NG_H */
