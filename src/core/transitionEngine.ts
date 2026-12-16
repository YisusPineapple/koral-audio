import type { KoralTrack } from './types';

export type TransitionMode = 'Off' | 'Fixed' | 'Adaptive' | 'Intelligent' | 'Custom';
export type TransitionCurveKind =
  | 'EqualPower'
  | 'Linear'
  | 'SCurve'
  | 'Exponential'
  | 'Logarithmic'
  | 'Cosine'
  | 'Smoothstep'
  | 'Asymmetric';

export type TransitionProfile =
  | 'DjContinuous'
  | 'Energetic'
  | 'AmbientRelaxed'
  | 'ClassicAlbum'
  | 'VoicePodcast';

export interface TransitionConfig {
  mode: TransitionMode;
  curve: TransitionCurveKind;
  profile: TransitionProfile;
  fixedMs: number;
  minMs: number;
  maxMs: number;
  curvePower: number;
  respectAlbums: boolean;
  trimSilence: boolean;
  avoidVocalOverlap: boolean;
  preserveLongTails: boolean;
  normalizeLoudnessBeforeMix: boolean;
  lowSpecDevice: boolean;
}

export interface TransitionPlan {
  shouldCrossfade: boolean;
  useGapless: boolean;
  overlapMs: number;
  trimOutroSilenceMs: number;
  skipIntroSilenceMs: number;
  outGainCompDb: number;
  inGainCompDb: number;
  outCurve: TransitionCurveKind;
  inCurve: TransitionCurveKind;
  dualDecoderActive: boolean;
  loudnessMatchApplied: boolean;
  ramOverheadKb: number;
  reason: string;
}

export const DEFAULT_TRANSITION_CONFIG: TransitionConfig = {
  mode: 'Intelligent',
  curve: 'EqualPower',
  profile: 'ClassicAlbum',
  fixedMs: 4000,
  minMs: 1200,
  maxMs: 12000,
  curvePower: 2.0,
  respectAlbums: true,
  trimSilence: true,
  avoidVocalOverlap: true,
  preserveLongTails: true,
  normalizeLoudnessBeforeMix: true,
  lowSpecDevice: false,
};

function profileDurationFactor(p: TransitionProfile): number {
  switch (p) {
    case 'DjContinuous':
      return 1.28;
    case 'Energetic':
      return 0.72;
    case 'AmbientRelaxed':
      return 1.35;
    case 'ClassicAlbum':
      return 0.55;
    case 'VoicePodcast':
      return 0.25;
  }
}

function areConsecutiveAlbumTracks(a: KoralTrack, b: KoralTrack): boolean {
  if (!a.album || a.album !== b.album) return false;
  if (a.discNumber !== b.discNumber) return false;
  if (a.trackNumber === 0 || b.trackNumber === 0) return true;
  return b.trackNumber === a.trackNumber + 1;
}

function estimateRamOverheadKb(lowSpec: boolean, dualActive: boolean): number {
  const ringSec = lowSpec ? 2 : 6;
  const streamKb = Math.floor((48000 * ringSec * 2 * 4) / 1024);
  return dualActive ? streamKb * 2 + (lowSpec ? 192 : 384) : streamKb;
}

export function planTransition(
  outgoing: KoralTrack,
  incoming: KoralTrack,
  cfg: TransitionConfig
): TransitionPlan {
  let outCurve: TransitionCurveKind = cfg.curve === 'Asymmetric' ? 'Exponential' : cfg.curve;
  let inCurve: TransitionCurveKind = cfg.curve === 'Asymmetric' ? 'Logarithmic' : cfg.curve;

  const trimOutroSilenceMs = cfg.trimSilence ? outgoing.trailingSilenceMs : 0;
  const skipIntroSilenceMs = cfg.trimSilence ? incoming.leadingSilenceMs : 0;

  let outGainCompDb = 0;
  let inGainCompDb = 0;
  let loudnessMatchApplied = false;
  if (cfg.normalizeLoudnessBeforeMix) {
    const targetLufs = -14.0;
    outGainCompDb = Math.max(-9, Math.min(9, targetLufs - outgoing.integratedLufs));
    inGainCompDb = Math.max(-9, Math.min(9, targetLufs - incoming.integratedLufs));
    loudnessMatchApplied = Math.abs(outgoing.integratedLufs - incoming.integratedLufs) >= 0.3;
  }

  if (cfg.mode === 'Off') {
    return {
      shouldCrossfade: false,
      useGapless: true,
      overlapMs: 0,
      trimOutroSilenceMs,
      skipIntroSilenceMs,
      outGainCompDb,
      inGainCompDb,
      outCurve,
      inCurve,
      dualDecoderActive: false,
      loudnessMatchApplied,
      ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, false),
      reason: 'Crossfade off -> gapless playback',
    };
  }

  if (outgoing.isSpokenWord || incoming.isSpokenWord || cfg.profile === 'VoicePodcast') {
    return {
      shouldCrossfade: false,
      useGapless: true,
      overlapMs: 0,
      trimOutroSilenceMs,
      skipIntroSilenceMs,
      outGainCompDb,
      inGainCompDb,
      outCurve,
      inCurve,
      dualDecoderActive: false,
      loudnessMatchApplied,
      ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, false),
      reason: 'Voice/spoken-word rule -> silence trim + gapless without vocal bleed',
    };
  }

  if (cfg.respectAlbums && areConsecutiveAlbumTracks(outgoing, incoming)) {
    return {
      shouldCrossfade: false,
      useGapless: true,
      overlapMs: 0,
      trimOutroSilenceMs: 0,
      skipIntroSilenceMs: 0,
      outGainCompDb,
      inGainCompDb,
      outCurve,
      inCurve,
      dualDecoderActive: false,
      loudnessMatchApplied,
      ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, false),
      reason: 'Consecutive album sequence preserved -> pure gapless handoff',
    };
  }

  const safeCapOut = outgoing.durationMs > 0 ? Math.floor(outgoing.durationMs / 4) : cfg.maxMs;
  const safeCapIn = incoming.durationMs > 0 ? Math.floor(incoming.durationMs / 4) : cfg.maxMs;
  const hwCap = cfg.lowSpecDevice ? 4000 : 8000;
  const maxAllowed = Math.min(cfg.maxMs, safeCapOut, safeCapIn, hwCap);

  if (maxAllowed < 300) {
    return {
      shouldCrossfade: false,
      useGapless: true,
      overlapMs: 0,
      trimOutroSilenceMs,
      skipIntroSilenceMs,
      outGainCompDb,
      inGainCompDb,
      outCurve,
      inCurve,
      dualDecoderActive: false,
      loudnessMatchApplied,
      ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, false),
      reason: 'Track too short for overlap -> clean gapless',
    };
  }

  if (cfg.mode === 'Fixed') {
    const minFloor = Math.min(cfg.minMs, maxAllowed);
    const overlapMs = Math.max(minFloor, Math.min(maxAllowed, cfg.fixedMs));
    return {
      shouldCrossfade: overlapMs > 0,
      useGapless: overlapMs === 0,
      overlapMs,
      trimOutroSilenceMs,
      skipIntroSilenceMs,
      outGainCompDb,
      inGainCompDb,
      outCurve,
      inCurve,
      dualDecoderActive: overlapMs > 0,
      loudnessMatchApplied,
      ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, overlapMs > 0),
      reason: 'Smart fixed crossfade (silence trim + LUFS match)',
    };
  }

  let targetMs = (cfg.minMs + cfg.maxMs) * 0.45 * profileDurationFactor(cfg.profile);
  if (outgoing.abruptEnding) targetMs = Math.min(targetMs, 1800);
  if (cfg.preserveLongTails && (outgoing.hasReverbTail || outgoing.lowEnergyTailMs > 2000)) {
    const tailCap = Math.max(outgoing.lowEnergyTailMs, 1500);
    targetMs = Math.max(targetMs, Math.min(tailCap, cfg.maxMs));
  }
  if (incoming.progressiveIntro) targetMs += 1400;
  if (cfg.avoidVocalOverlap && (outgoing.hasVocalsAtEnd || incoming.hasVocalsAtStart)) {
    targetMs = Math.min(targetMs, 2200);
  }

  if (cfg.mode === 'Intelligent' && outgoing.precomputedBpm > 40 && incoming.precomputedBpm > 40) {
    const bpmDiff = Math.abs(outgoing.precomputedBpm - incoming.precomputedBpm);
    if (bpmDiff <= 6) {
      const beatMs = 60000 / ((outgoing.precomputedBpm + incoming.precomputedBpm) * 0.5);
      targetMs = beatMs * 8;
    } else if (bpmDiff >= 28) {
      targetMs *= 0.72;
    }
  }

  const resolved = Math.max(Math.min(cfg.minMs, maxAllowed), Math.min(maxAllowed, Math.round(targetMs)));
  if (cfg.mode === 'Intelligent' && cfg.curve !== 'Asymmetric') {
    if (outgoing.hasReverbTail && incoming.progressiveIntro) {
      outCurve = 'SCurve';
      inCurve = 'Logarithmic';
    } else if (outgoing.abruptEnding) {
      outCurve = 'Exponential';
      inCurve = 'Smoothstep';
    }
  }

  const shouldCrossfade = resolved >= 300;
  return {
    shouldCrossfade,
    useGapless: !shouldCrossfade,
    overlapMs: resolved,
    trimOutroSilenceMs,
    skipIntroSilenceMs,
    outGainCompDb,
    inGainCompDb,
    outCurve,
    inCurve,
    dualDecoderActive: shouldCrossfade,
    loudnessMatchApplied,
    ramOverheadKb: estimateRamOverheadKb(cfg.lowSpecDevice, shouldCrossfade),
    reason: cfg.lowSpecDevice
      ? 'AutoMix Low-Spec (<=4s cap, 2s ring buffer, 0% live FFT)'
      : 'Adaptive boundary plan (zero live FFT spike)',
  };
}

export function evalCurveGain(curve: TransitionCurveKind, progress: number, power = 2.0, isIncoming = false): number {
  const t = Math.max(0, Math.min(1, progress));
  const x = isIncoming ? t : 1 - t;
  switch (curve) {
    case 'Linear':
      return x;
    case 'EqualPower':
      return isIncoming ? Math.sin(t * Math.PI * 0.5) : Math.cos(t * Math.PI * 0.5);
    case 'SCurve': {
      const s = t * t * (3 - 2 * t);
      return isIncoming ? s : 1 - s;
    }
    case 'Exponential':
      return Math.pow(x, Math.max(0.5, power));
    case 'Logarithmic':
      return Math.log10(1 + 9 * x);
    case 'Cosine':
      return 0.5 * (1 + Math.cos((1 - x) * Math.PI));
    case 'Smoothstep': {
      const s = t * t * t * (t * (t * 6 - 15) + 10);
      return isIncoming ? s : 1 - s;
    }
    case 'Asymmetric':
      return isIncoming ? Math.log10(1 + 9 * t) : Math.pow(1 - t, Math.max(0.5, power));
  }
}
