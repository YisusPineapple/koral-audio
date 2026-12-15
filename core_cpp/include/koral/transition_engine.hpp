#pragma once

#include "phazor_ng.h"
#include "koral/track.hpp"
#include <cstdint>
#include <string>

namespace koral {

enum class TransitionMode {
  Off,
  Fixed,
  Adaptive,
  Intelligent,
  Custom
};

enum class TransitionCurveKind {
  Linear,
  EqualPower,
  SCurve,
  Exponential,
  Logarithmic,
  Cosine,
  Smoothstep,
  Asymmetric
};

enum class TransitionProfile {
  DjContinuous,
  Energetic,
  AmbientRelaxed,
  ClassicAlbum,
  VoicePodcast
};

enum class PreAnalysisPolicy {
  MinimumEfficient, /* Background silence & low-energy tail detection only (zero live FFT/BPM) */
  Balanced,         /* Silence + RMS loudness compensation */
  AdvancedOptional  /* Uses pre-computed BPM/Key if already stored; never blocks playback */
};

struct TrackTransitionHints {
  uint64_t track_id = 0;
  std::string album;
  uint32_t disc_number = 0;
  uint32_t track_number = 0;
  uint64_t duration_ms = 0;

  /* Pre-computed offline acoustic characteristics (stored in SQLite audio_features) */
  uint32_t leading_silence_ms = 0;
  uint32_t trailing_silence_ms = 0;
  uint32_t low_energy_tail_ms = 0;
  bool abrupt_ending = false;
  bool progressive_intro = false;
  bool has_reverb_tail = false;
  bool has_vocals_at_start = false;
  bool has_vocals_at_end = false;
  bool is_spoken_word = false;
  float integrated_lufs = -14.0f;
  float precomputed_bpm = 0.0f;
  std::string precomputed_key;
};

struct TransitionConfig {
  TransitionMode mode = TransitionMode::Intelligent;
  TransitionCurveKind curve = TransitionCurveKind::EqualPower;
  phazor_transition_curve_t asymmetric_out_curve = PHAZOR_CURVE_EXPONENTIAL;
  phazor_transition_curve_t asymmetric_in_curve = PHAZOR_CURVE_LOGARITHMIC;
  TransitionProfile profile = TransitionProfile::ClassicAlbum;
  uint32_t fixed_ms = 4000;
  uint32_t min_ms = 1200;
  uint32_t max_ms = 12000;
  float curve_power = 2.0f;

  /* Protection & musical rules */
  bool respect_albums = true;
  bool trim_silence = true;
  bool avoid_vocal_overlap = true;
  bool preserve_long_tails = true;
  bool normalize_loudness_before_mix = true;
  bool smart_fixed_trim_silence = true;
  bool smart_fixed_respect_albums = true;
  bool bypass_on_manual_skip = false;
  PreAnalysisPolicy analysis_policy = PreAnalysisPolicy::Balanced;

  /* Dual-decoder memory/CPU budget on weak Android/Linux hardware */
  uint32_t max_dual_decoder_ms = 8000;
  bool low_spec_device = false;
};

struct TransitionPlan {
  bool should_crossfade = false;
  bool use_gapless = true;
  uint32_t overlap_ms = 0;
  uint32_t trim_outro_silence_ms = 0;
  uint32_t skip_intro_silence_ms = 0;
  float out_gain_comp_db = 0.0f;
  float in_gain_comp_db = 0.0f;
  phazor_transition_curve_t phazor_out_curve = PHAZOR_CURVE_EQUAL_POWER;
  phazor_transition_curve_t phazor_in_curve = PHAZOR_CURVE_EQUAL_POWER;
  bool dual_decoder_active = false;
  bool single_pass_post_mix_dsp = true;
  bool zero_live_fft = true;
  bool loudness_match_applied = false;
  uint32_t ram_overhead_kb = 0;
  std::string reason;
};

class AdaptiveTransitionEngine {
public:
  static TransitionPlan plan_transition(const TrackTransitionHints &outgoing,
                                        const TrackTransitionHints &incoming,
                                        const TransitionConfig &cfg);

  static TransitionPlan safe_fallback_on_error(const std::string &failure_reason);

  static phazor_transition_curve_t to_phazor_curve(TransitionCurveKind kind);

  static void apply_plan_to_phazor(phazor_config_t &phazor_cfg,
                                   const TransitionPlan &plan,
                                   float curve_power);
};

} // namespace koral
