#include "koral/transition_engine.hpp"
#include <algorithm>
#include <cmath>

namespace koral {

namespace {

float profile_duration_factor(TransitionProfile p) {
  switch (p) {
    case TransitionProfile::DjContinuous: return 1.28f;
    case TransitionProfile::Energetic: return 0.72f;
    case TransitionProfile::AmbientRelaxed: return 1.35f;
    case TransitionProfile::ClassicAlbum: return 0.55f;
    case TransitionProfile::VoicePodcast: return 0.25f;
  }
  return 1.0f;
}

bool are_consecutive_album_tracks(const TrackTransitionHints &a, const TrackTransitionHints &b) {
  if (a.album.empty() || a.album != b.album) return false;
  if (a.disc_number != b.disc_number) return false;
  if (a.track_number == 0 || b.track_number == 0) return true;
  return b.track_number == a.track_number + 1;
}

} // namespace

phazor_transition_curve_t AdaptiveTransitionEngine::to_phazor_curve(TransitionCurveKind kind) {
  switch (kind) {
    case TransitionCurveKind::Linear: return PHAZOR_CURVE_LINEAR;
    case TransitionCurveKind::EqualPower: return PHAZOR_CURVE_EQUAL_POWER;
    case TransitionCurveKind::SCurve: return PHAZOR_CURVE_S_CURVE;
    case TransitionCurveKind::Exponential: return PHAZOR_CURVE_EXPONENTIAL;
    case TransitionCurveKind::Logarithmic: return PHAZOR_CURVE_LOGARITHMIC;
    case TransitionCurveKind::Cosine: return PHAZOR_CURVE_COSINE;
    case TransitionCurveKind::Smoothstep: return PHAZOR_CURVE_SMOOTHSTEP;
    case TransitionCurveKind::Asymmetric: return PHAZOR_CURVE_EXPONENTIAL;
  }
  return PHAZOR_CURVE_EQUAL_POWER;
}

namespace {

uint32_t estimate_ram_overhead_kb(const TransitionConfig &cfg, bool dual_active) {
  uint32_t ring_sec = cfg.low_spec_device ? 2U : 6U;
  uint32_t stream_kb = (48000U * ring_sec * 2U * 4U) / 1024U;
  return dual_active ? (stream_kb * 2U + (cfg.low_spec_device ? 192U : 384U)) : stream_kb;
}

} // namespace

TransitionPlan AdaptiveTransitionEngine::plan_transition(const TrackTransitionHints &outgoing,
                                                         const TrackTransitionHints &incoming,
                                                         const TransitionConfig &cfg) {
  TransitionPlan plan;
  plan.phazor_out_curve = (cfg.curve == TransitionCurveKind::Asymmetric)
                              ? cfg.asymmetric_out_curve
                              : to_phazor_curve(cfg.curve);
  plan.phazor_in_curve = (cfg.curve == TransitionCurveKind::Asymmetric)
                             ? cfg.asymmetric_in_curve
                             : to_phazor_curve(cfg.curve);
  plan.single_pass_post_mix_dsp = true;
  plan.zero_live_fft = true;

  bool should_trim = (cfg.mode == TransitionMode::Fixed) ? cfg.smart_fixed_trim_silence : cfg.trim_silence;
  if (should_trim) {
    plan.trim_outro_silence_ms = outgoing.trailing_silence_ms;
    plan.skip_intro_silence_ms = incoming.leading_silence_ms;
  }

  if (cfg.normalize_loudness_before_mix) {
    const float kTargetLufs = -14.0f;
    plan.out_gain_comp_db = std::clamp(kTargetLufs - outgoing.integrated_lufs, -9.0f, 9.0f);
    plan.in_gain_comp_db = std::clamp(kTargetLufs - incoming.integrated_lufs, -9.0f, 9.0f);
    plan.loudness_match_applied = std::fabs(outgoing.integrated_lufs - incoming.integrated_lufs) >= 0.3f;
  }

  if (cfg.mode == TransitionMode::Off) {
    plan.should_crossfade = false;
    plan.use_gapless = true;
    plan.overlap_ms = 0;
    plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, false);
    plan.reason = "Crossfade off -> gapless playback";
    return plan;
  }

  /* Spoken word / podcast protection */
  if (outgoing.is_spoken_word || incoming.is_spoken_word ||
      cfg.profile == TransitionProfile::VoicePodcast) {
    plan.should_crossfade = false;
    plan.use_gapless = true;
    plan.overlap_ms = 0;
    plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, false);
    plan.reason = "Voice/spoken-word rule -> silence trim + gapless without vocal bleed";
    return plan;
  }

  /* Album continuity preservation */
  bool respect_album_here = (cfg.mode == TransitionMode::Fixed)
                                ? (cfg.smart_fixed_respect_albums && cfg.respect_albums)
                                : cfg.respect_albums;
  if (respect_album_here && are_consecutive_album_tracks(outgoing, incoming)) {
    plan.should_crossfade = false;
    plan.use_gapless = true;
    plan.overlap_ms = 0;
    plan.trim_outro_silence_ms = 0;
    plan.skip_intro_silence_ms = 0;
    plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, false);
    plan.reason = "Consecutive album sequence preserved -> pure gapless handoff";
    return plan;
  }

  uint32_t safe_cap_out = outgoing.duration_ms > 0 ? static_cast<uint32_t>(outgoing.duration_ms / 4ULL) : cfg.max_ms;
  uint32_t safe_cap_in = incoming.duration_ms > 0 ? static_cast<uint32_t>(incoming.duration_ms / 4ULL) : cfg.max_ms;
  uint32_t hw_cap = cfg.low_spec_device ? std::min<uint32_t>(cfg.max_dual_decoder_ms, 4000U) : cfg.max_dual_decoder_ms;
  uint32_t max_allowed = std::min({cfg.max_ms, safe_cap_out, safe_cap_in, hw_cap});

  if (max_allowed < 300U) {
    plan.should_crossfade = false;
    plan.use_gapless = true;
    plan.overlap_ms = 0;
    plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, false);
    plan.reason = "Track too short for overlap -> clean gapless";
    return plan;
  }

  if (cfg.mode == TransitionMode::Fixed) {
    uint32_t min_floor = std::min(cfg.min_ms, max_allowed);
    uint32_t d = std::clamp(cfg.fixed_ms, min_floor, max_allowed);
    plan.should_crossfade = d > 0;
    plan.use_gapless = !plan.should_crossfade;
    plan.overlap_ms = d;
    plan.dual_decoder_active = plan.should_crossfade;
    plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, plan.dual_decoder_active);
    plan.reason = "Smart fixed crossfade (silence trim + LUFS match + single-pass post-mix DSP)";
    return plan;
  }

  /* Adaptive / Intelligent / Custom planning from lightweight pre-analyzed metadata */
  float target_ms = static_cast<float>(cfg.min_ms + cfg.max_ms) * 0.45f;
  target_ms *= profile_duration_factor(cfg.profile);

  if (outgoing.abrupt_ending) {
    target_ms = std::min(target_ms, 1800.0f);
  }
  if (cfg.preserve_long_tails && (outgoing.has_reverb_tail || outgoing.low_energy_tail_ms > 2000)) {
    uint32_t tail_cap = std::max(outgoing.low_energy_tail_ms, 1500U);
    target_ms = std::max(target_ms, static_cast<float>(std::min(tail_cap, cfg.max_ms)));
  }
  if (incoming.progressive_intro) {
    target_ms += 1400.0f;
  }
  if (cfg.avoid_vocal_overlap && (outgoing.has_vocals_at_end || incoming.has_vocals_at_start)) {
    target_ms = std::min(target_ms, 2200.0f);
  }

  if (cfg.mode == TransitionMode::Intelligent &&
      cfg.analysis_policy == PreAnalysisPolicy::AdvancedOptional &&
      outgoing.precomputed_bpm > 40.0f && incoming.precomputed_bpm > 40.0f) {
    float bpm_diff = std::fabs(outgoing.precomputed_bpm - incoming.precomputed_bpm);
    if (bpm_diff <= 6.0f) {
      float beat_ms = 60000.0f / ((outgoing.precomputed_bpm + incoming.precomputed_bpm) * 0.5f);
      target_ms = beat_ms * 8.0f;
    } else if (bpm_diff >= 28.0f) {
      target_ms *= 0.72f;
    }
  }

  uint32_t resolved = std::clamp(static_cast<uint32_t>(std::round(target_ms)),
                                 std::min(cfg.min_ms, max_allowed),
                                 max_allowed);

  /* Asymmetric tailoring when Mode == Intelligent and vocals/abrupt edges differ */
  if (cfg.mode == TransitionMode::Intelligent && cfg.curve != TransitionCurveKind::Asymmetric) {
    if (outgoing.has_reverb_tail && incoming.progressive_intro) {
      plan.phazor_out_curve = PHAZOR_CURVE_S_CURVE;
      plan.phazor_in_curve = PHAZOR_CURVE_LOGARITHMIC;
    } else if (outgoing.abrupt_ending) {
      plan.phazor_out_curve = PHAZOR_CURVE_EXPONENTIAL;
      plan.phazor_in_curve = PHAZOR_CURVE_SMOOTHSTEP;
    }
  }

  plan.should_crossfade = resolved >= 300U;
  plan.use_gapless = !plan.should_crossfade;
  plan.overlap_ms = resolved;
  plan.dual_decoder_active = plan.should_crossfade;
  plan.ram_overhead_kb = estimate_ram_overhead_kb(cfg, plan.dual_decoder_active);
  plan.reason = cfg.low_spec_device
                    ? "AutoMix Low-Spec (<=4s cap, 2s ring buffer, 0% live FFT)"
                    : "Adaptive boundary plan (no live FFT/BPM CPU spike)";
  return plan;
}

TransitionPlan AdaptiveTransitionEngine::safe_fallback_on_error(const std::string &failure_reason) {
  TransitionPlan fallback;
  fallback.should_crossfade = false;
  fallback.use_gapless = true;
  fallback.overlap_ms = 0;
  fallback.dual_decoder_active = false;
  fallback.ram_overhead_kb = 768U;
  fallback.reason = "Safe gapless fallback: " + failure_reason;
  return fallback;
}

void AdaptiveTransitionEngine::apply_plan_to_phazor(phazor_config_t &phazor_cfg,
                                                   const TransitionPlan &plan,
                                                   float curve_power) {
  phazor_cfg.gapless_enabled = true;
  phazor_cfg.crossfade_ms = plan.should_crossfade ? plan.overlap_ms : 0U;
  phazor_cfg.crossfade_out_curve = plan.phazor_out_curve;
  phazor_cfg.crossfade_in_curve = plan.phazor_in_curve;
  phazor_cfg.crossfade_curve_power = std::clamp(curve_power, 0.5f, 4.0f);
}

} // namespace koral
