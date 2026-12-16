import type { KoralTrack } from '../core/types';

export const EQ10_FREQS = [31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000];
export const EQ15_FREQS = [25, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000];
export const EQ31_FREQS = [
  20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160,
  200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
  2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000,
];

export type EqBandCount = 10 | 15 | 31;
export type ReplayGainMode = 'Off' | 'Track' | 'Album' | 'Auto';
export type Bs2bPreset = 'Off' | 'Default' | 'CMoy' | 'JMeier';

export interface EqPreset {
  id: string;
  name: string;
  gains10: number[];
}

export const EQ_PRESETS: EqPreset[] = [
  { id: 'flat', name: 'Flat (Reference)', gains10: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0] },
  { id: 'studio_ref', name: 'Studio Monitor', gains10: [1.5, 1.0, 0, -0.5, 0, 0.5, 1.0, 1.5, 2.0, 1.5] },
  { id: 'bass_boost', name: 'Deep Sub-Bass', gains10: [5.5, 4.5, 3.0, 1.5, 0, 0, 0, 0.5, 1.0, 1.0] },
  { id: 'vocal', name: 'Vocal Presence', gains10: [-2.0, -1.5, -0.5, 1.0, 2.5, 3.5, 3.0, 1.5, 0.5, -0.5] },
  { id: 'warm_tube', name: 'Warm Analog Tube', gains10: [2.5, 3.0, 2.0, 1.0, 0.5, 0, -0.5, -1.0, -1.5, -2.0] },
  { id: 'classical', name: 'Classical Hall', gains10: [3.0, 2.0, 1.0, 0, -0.5, -0.5, 0, 1.5, 2.5, 3.5] },
  { id: 'electronic', name: 'Electronic / Club', gains10: [4.5, 3.5, 1.5, 0, -1.5, 0, 1.0, 2.5, 3.5, 4.0] },
  { id: 'jazz', name: 'Acoustic Jazz', gains10: [2.0, 1.5, 0.5, 1.5, -1.0, -1.0, 0.5, 1.5, 2.0, 2.5] },
  { id: 'rock', name: 'Rock Punch', gains10: [4.0, 3.0, 1.5, -1.0, -1.5, 0.5, 2.0, 3.0, 3.5, 3.0] },
  { id: 'late_night', name: 'Late Night Low-Vol', gains10: [4.0, 3.0, 1.0, 0, 0.5, 1.0, 1.5, 2.0, 2.5, 2.0] },
  { id: 'treble_air', name: 'Air & Sparkle', gains10: [-1.0, -0.5, 0, 0, 0, 0.5, 1.5, 3.0, 4.5, 5.5] },
  { id: 'harman', name: 'Harman Target Curve', gains10: [3.5, 3.0, 1.5, 0, -0.5, 0, 1.0, 2.0, 1.5, 0.5] },
  { id: 'hiphop', name: '808 & Crisp Snare', gains10: [5.0, 4.5, 2.0, 0.5, -1.0, -0.5, 1.0, 2.5, 2.0, 1.5] },
  { id: 'lofi', name: 'Lo-Fi Tape Roll', gains10: [1.5, 2.5, 2.0, 1.0, 0, -1.0, -2.5, -4.0, -5.5, -7.0] },
  { id: 'podcast', name: 'Voice / Podcast', gains10: [-6.0, -4.0, -1.0, 1.5, 3.0, 3.5, 2.5, 1.0, -1.0, -3.0] },
  { id: 'v_shape', name: 'Dynamic V-Shape', gains10: [4.5, 3.5, 1.5, -1.5, -2.5, -2.0, 0.5, 2.5, 4.0, 4.5] },
];

export interface DspSettings {
  eqEnabled: boolean;
  bandCount: EqBandCount;
  gainsDb: number[]; // length 31
  preampDb: number;
  autoHeadroom: boolean;
  rgMode: ReplayGainMode;
  targetLufs: number;
  rgPreampDb: number;
  softLimiter: boolean;
  bs2bPreset: Bs2bPreset;
  volume: number; // 0..1
  speed: number; // 0.5..1.5
  balance: number; // -1..1
}

export interface BitPerfectDiag {
  isBitPerfect: boolean;
  reasons: string[];
}

export function interpolatePresetTo31(gains10: number[]): number[] {
  return EQ31_FREQS.map((f) => {
    const logF = Math.log10(f);
    for (let i = 0; i < EQ10_FREQS.length - 1; i++) {
      const f0 = Math.log10(EQ10_FREQS[i]);
      const f1 = Math.log10(EQ10_FREQS[i + 1]);
      if (logF <= f0) return gains10[0];
      if (logF >= f0 && logF <= f1) {
        const t = (logF - f0) / (f1 - f0);
        return Number((gains10[i] * (1 - t) + gains10[i + 1] * t).toFixed(1));
      }
    }
    return gains10[gains10.length - 1];
  });
}

export function getActiveFreqs(bandCount: EqBandCount): number[] {
  if (bandCount === 31) return EQ31_FREQS;
  if (bandCount === 15) return EQ15_FREQS;
  return EQ10_FREQS;
}

export function computeAutoHeadroomDb(gains: number[], activeCount: number): number {
  let maxBoost = 0;
  for (let i = 0; i < activeCount; i++) {
    const g = Math.max(-12, Math.min(12, gains[i] ?? 0));
    if (g > maxBoost) maxBoost = g;
  }
  return -maxBoost;
}

export function computeReplayGainDb(dsp: DspSettings, track: KoralTrack | null): number {
  if (dsp.rgMode === 'Off' || !track) return 0;
  let baseDb = 0;
  if (dsp.rgMode === 'Track') {
    baseDb = track.rgTrackGain;
  } else if (dsp.rgMode === 'Album') {
    baseDb = track.rgAlbumGain;
  } else {
    // Auto (-18 LUFS target calibration)
    baseDb = track.rgTrackGain + (dsp.targetLufs - -18);
  }
  const totalDb = baseDb + dsp.rgPreampDb;
  const peak = dsp.rgMode === 'Album' ? track.rgAlbumPeak : track.rgTrackPeak;
  if (peak > 0 && Math.pow(10, totalDb / 20) * peak > 1.0 && !dsp.softLimiter) {
    return Math.min(totalDb, -20 * Math.log10(peak));
  }
  return Math.max(-18, Math.min(12, totalDb));
}

export function diagnoseBitPerfect(dsp: DspSettings, crossfadeActive: boolean): BitPerfectDiag {
  const reasons: string[] = [];
  if (Math.abs(dsp.volume - 1.0) > 0.005) reasons.push('Digital Volume != 100%');
  if (dsp.eqEnabled) reasons.push(`${dsp.bandCount}-Band Parametric EQ active`);
  if (dsp.bs2bPreset !== 'Off') reasons.push(`BS2B Crossfeed (${dsp.bs2bPreset}) active`);
  if (dsp.rgMode !== 'Off') reasons.push(`ReplayGain (${dsp.rgMode}) active`);
  if (Math.abs(dsp.speed - 1.0) > 0.005) reasons.push(`Playback Speed ${dsp.speed.toFixed(2)}x`);
  if (Math.abs(dsp.balance) > 0.01) reasons.push('Stereo Balance shifted');
  if (crossfadeActive) reasons.push('Crossfade mixer active');
  return {
    isBitPerfect: reasons.length === 0,
    reasons,
  };
}

function dbToLinear(db: number): number {
  return Math.pow(10, db / 20);
}

/**
 * Web Audio implementation of Phazor-NG C17 DSP pipeline:
 * Source -> Preamp/AutoHeadroom/ReplayGain -> 10/15/31-Band Biquad EQ -> BS2B Crossfeed -> Pan -> Soft Limiter -> Master -> Analyser
 */
export class PhazorWebEngine {
  private ctx: AudioContext | null = null;
  private sourceNode: AudioBufferSourceNode | null = null;
  private currentBuffer: AudioBuffer | null = null;
  private preGain: GainNode | null = null;
  private eqFilters: BiquadFilterNode[] = [];
  private bs2bBypassGain: GainNode | null = null;
  private bs2bWetGain: GainNode | null = null;
  private bs2bCrossLowL: BiquadFilterNode | null = null;
  private bs2bCrossLowR: BiquadFilterNode | null = null;
  private bs2bCrossGainL: GainNode | null = null;
  private bs2bCrossGainR: GainNode | null = null;
  private panner: StereoPannerNode | null = null;
  private limiter: DynamicsCompressorNode | null = null;
  private masterGain: GainNode | null = null;
  private analyser: AnalyserNode | null = null;

  private startedAtCtxTime = 0;
  private offsetSec = 0;
  private playing = false;
  private bufferCache = new Map<string, AudioBuffer>();
  private onEndedCallback: (() => void) | null = null;

  private ensureContext(): AudioContext {
    if (this.ctx) return this.ctx;
    const AudioCtx = window.AudioContext || (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
    const ctx = new AudioCtx();
    this.ctx = ctx;

    this.preGain = ctx.createGain();
    this.eqFilters = EQ31_FREQS.map((freq) => {
      const f = ctx.createBiquadFilter();
      f.type = 'peaking';
      f.frequency.value = freq;
      f.Q.value = 4.318;
      f.gain.value = 0;
      return f;
    });

    // Chain EQ nodes
    this.preGain.connect(this.eqFilters[0]);
    for (let i = 0; i < this.eqFilters.length - 1; i++) {
      this.eqFilters[i].connect(this.eqFilters[i + 1]);
    }
    const postEq = this.eqFilters[this.eqFilters.length - 1];

    // BS2B Crossfeed parallel network (Dry vs Crossfed)
    this.bs2bBypassGain = ctx.createGain();
    this.bs2bWetGain = ctx.createGain();
    this.bs2bBypassGain.gain.value = 1;
    this.bs2bWetGain.gain.value = 0;

    const splitter = ctx.createChannelSplitter(2);
    const merger = ctx.createChannelMerger(2);
    this.bs2bCrossLowL = ctx.createBiquadFilter();
    this.bs2bCrossLowR = ctx.createBiquadFilter();
    this.bs2bCrossLowL.type = 'lowpass';
    this.bs2bCrossLowR.type = 'lowpass';
    this.bs2bCrossLowL.frequency.value = 700;
    this.bs2bCrossLowR.frequency.value = 700;

    this.bs2bCrossGainL = ctx.createGain();
    this.bs2bCrossGainR = ctx.createGain();
    this.bs2bCrossGainL.gain.value = 0.45;
    this.bs2bCrossGainR.gain.value = 0.45;

    postEq.connect(this.bs2bBypassGain);
    postEq.connect(splitter);

    // Direct channels + crossfed opposite channel
    splitter.connect(merger, 0, 0);
    splitter.connect(merger, 1, 1);
    splitter.connect(this.bs2bCrossLowL, 1);
    splitter.connect(this.bs2bCrossLowR, 0);
    this.bs2bCrossLowL.connect(this.bs2bCrossGainL);
    this.bs2bCrossLowR.connect(this.bs2bCrossGainR);
    this.bs2bCrossGainL.connect(merger, 0, 0);
    this.bs2bCrossGainR.connect(merger, 0, 1);
    merger.connect(this.bs2bWetGain);

    this.panner = ctx.createStereoPanner();
    this.limiter = ctx.createDynamicsCompressor();
    this.limiter.threshold.value = -1.0;
    this.limiter.knee.value = 6.0;
    this.limiter.ratio.value = 12.0;
    this.limiter.attack.value = 0.002;
    this.limiter.release.value = 0.08;

    this.masterGain = ctx.createGain();
    this.analyser = ctx.createAnalyser();
    this.analyser.fftSize = 256;
    this.analyser.smoothingTimeConstant = 0.78;

    this.bs2bBypassGain.connect(this.panner);
    this.bs2bWetGain.connect(this.panner);
    this.panner.connect(this.limiter);
    this.limiter.connect(this.masterGain);
    this.masterGain.connect(this.analyser);
    this.analyser.connect(ctx.destination);

    return ctx;
  }

  public setOnEnded(cb: () => void) {
    this.onEndedCallback = cb;
  }

  public applyDsp(dsp: DspSettings, track: KoralTrack | null) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;

    const activeFreqs = getActiveFreqs(dsp.bandCount);
    const q = dsp.bandCount === 31 ? 4.318 : 1.414;
    const headroomDb = dsp.eqEnabled && dsp.autoHeadroom ? computeAutoHeadroomDb(dsp.gainsDb, activeFreqs.length) : 0;
    const rgDb = computeReplayGainDb(dsp, track);
    const preDb = (dsp.eqEnabled ? dsp.preampDb + headroomDb : 0) + rgDb;

    this.preGain?.gain.setTargetAtTime(dbToLinear(preDb), now, 0.02);

    this.eqFilters.forEach((filter, idx) => {
      if (!dsp.eqEnabled || idx >= activeFreqs.length) {
        filter.gain.setTargetAtTime(0, now, 0.015);
      } else {
        filter.frequency.setTargetAtTime(activeFreqs[idx], now, 0.015);
        filter.Q.setTargetAtTime(q, now, 0.015);
        filter.gain.setTargetAtTime(dsp.gainsDb[idx] ?? 0, now, 0.015);
      }
    });

    if (this.bs2bBypassGain && this.bs2bWetGain && this.bs2bCrossLowL && this.bs2bCrossLowR && this.bs2bCrossGainL && this.bs2bCrossGainR) {
      if (dsp.bs2bPreset === 'Off') {
        this.bs2bBypassGain.gain.setTargetAtTime(1, now, 0.02);
        this.bs2bWetGain.gain.setTargetAtTime(0, now, 0.02);
      } else {
        const fcut = dsp.bs2bPreset === 'JMeier' ? 650 : 700;
        const feed = dsp.bs2bPreset === 'JMeier' ? 0.56 : dsp.bs2bPreset === 'CMoy' ? 0.42 : 0.34;
        this.bs2bCrossLowL.frequency.setTargetAtTime(fcut, now, 0.02);
        this.bs2bCrossLowR.frequency.setTargetAtTime(fcut, now, 0.02);
        this.bs2bCrossGainL.gain.setTargetAtTime(feed, now, 0.02);
        this.bs2bCrossGainR.gain.setTargetAtTime(feed, now, 0.02);
        this.bs2bBypassGain.gain.setTargetAtTime(0, now, 0.02);
        this.bs2bWetGain.gain.setTargetAtTime(0.84, now, 0.02);
      }
    }

    this.panner?.pan.setTargetAtTime(dsp.balance, now, 0.02);
    this.masterGain?.gain.setTargetAtTime(dsp.volume, now, 0.02);
    if (this.limiter) {
      this.limiter.threshold.setTargetAtTime(dsp.softLimiter ? -1.0 : 0, now, 0.02);
      this.limiter.ratio.setTargetAtTime(dsp.softLimiter ? 12 : 1, now, 0.02);
    }
    if (this.sourceNode) {
      this.sourceNode.playbackRate.setTargetAtTime(dsp.speed, now, 0.02);
    }
  }

  private generateSynthBuffer(ctx: AudioContext, track: KoralTrack): AudioBuffer {
    const sr = ctx.sampleRate;
    const durationSec = Math.max(8, Math.min(45, track.durationMs / 1000));
    const len = Math.floor(sr * durationSec);
    const buffer = ctx.createBuffer(2, len, sr);
    const L = buffer.getChannelData(0);
    const R = buffer.getChannelData(1);

    const preset = track.synthPreset ?? 'fragments';
    const chord =
      preset === 'subbass'
        ? [55, 110, 165, 220, 330]
        : preset === 'harmonics'
          ? [220, 277.18, 329.63, 440, 659.25]
          : preset === 'ambient'
            ? [146.83, 220, 293.66, 369.99, 440]
            : [130.81, 196.0, 246.94, 293.66, 392.0];

    const pulseHz = track.precomputedBpm > 0 ? track.precomputedBpm / 60 : 1.8;

    for (let i = 0; i < len; i++) {
      const t = i / sr;
      const envIn = Math.min(1, t / 0.6);
      const envOut = Math.min(1, (durationSec - t) / 1.2);
      const groove = 0.65 + 0.35 * Math.pow(0.5 + 0.5 * Math.sin(2 * Math.PI * pulseHz * t), 2);
      let sL = 0;
      let sR = 0;

      for (let h = 0; h < chord.length; h++) {
        const freq = chord[h] * (1 + 0.0015 * Math.sin(2 * Math.PI * 0.18 * t + h));
        const amp = 0.14 / (1 + h * 0.45);
        const phase = 2 * Math.PI * freq * t;
        const panOffset = (h % 2 === 0 ? 1 : -1) * 0.18;
        sL += Math.sin(phase + panOffset) * amp;
        sR += Math.sin(phase - panOffset) * amp;
      }

      if (preset === 'subbass') {
        sL += Math.sin(2 * Math.PI * 55 * t) * 0.22 * groove;
        sR += Math.sin(2 * Math.PI * 55 * t) * 0.22 * groove;
      }

      const masterEnv = envIn * envOut * groove;
      L[i] = Math.tanh(sL * masterEnv * 1.15);
      R[i] = Math.tanh(sR * masterEnv * 1.15);
    }
    return buffer;
  }

  public async loadTrack(track: KoralTrack): Promise<number> {
    const ctx = this.ensureContext();
    const cached = this.bufferCache.get(track.id);
    if (cached) {
      this.currentBuffer = cached;
      return cached.duration * 1000;
    }

    let buf: AudioBuffer;
    if (track.objectUrl) {
      const resp = await fetch(track.objectUrl);
      const arr = await resp.arrayBuffer();
      buf = await ctx.decodeAudioData(arr);
    } else {
      buf = this.generateSynthBuffer(ctx, track);
    }
    this.bufferCache.set(track.id, buf);
    this.currentBuffer = buf;
    return buf.duration * 1000;
  }

  private stopSourceOnly() {
    if (this.sourceNode) {
      this.sourceNode.onended = null;
      try {
        this.sourceNode.stop();
      } catch {
        // ignore already stopped
      }
      this.sourceNode.disconnect();
      this.sourceNode = null;
    }
  }

  public async play(track: KoralTrack, dsp: DspSettings, fromSec?: number) {
    const ctx = this.ensureContext();
    if (ctx.state === 'suspended') {
      await ctx.resume();
    }
    if (!this.currentBuffer || !this.bufferCache.has(track.id)) {
      await this.loadTrack(track);
    }
    this.stopSourceOnly();
    if (!this.currentBuffer || !this.preGain) return;

    const startOffset = fromSec !== undefined ? Math.max(0, Math.min(this.currentBuffer.duration - 0.05, fromSec)) : this.offsetSec;
    const src = ctx.createBufferSource();
    src.buffer = this.currentBuffer;
    src.playbackRate.value = dsp.speed;
    src.connect(this.preGain);
    src.onended = () => {
      if (this.playing && this.sourceNode === src) {
        this.playing = false;
        this.offsetSec = 0;
        this.onEndedCallback?.();
      }
    };
    this.sourceNode = src;
    this.startedAtCtxTime = ctx.currentTime - startOffset / dsp.speed;
    this.offsetSec = startOffset;
    this.playing = true;
    this.applyDsp(dsp, track);
    src.start(0, startOffset);
  }

  public pause(speed: number) {
    if (!this.ctx || !this.playing) return;
    this.offsetSec = this.getPositionSec(speed);
    this.playing = false;
    this.stopSourceOnly();
  }

  public seek(sec: number, track: KoralTrack, dsp: DspSettings) {
    this.offsetSec = Math.max(0, sec);
    if (this.playing) {
      void this.play(track, dsp, this.offsetSec);
    }
  }

  public resetOffset() {
    this.offsetSec = 0;
    this.playing = false;
    this.stopSourceOnly();
  }

  public getPositionSec(speed: number): number {
    if (!this.ctx || !this.playing) return this.offsetSec;
    const elapsed = (this.ctx.currentTime - this.startedAtCtxTime) * speed;
    if (this.currentBuffer) {
      return Math.min(this.currentBuffer.duration, Math.max(0, elapsed));
    }
    return Math.max(0, elapsed);
  }

  public getFrequencyData(out: Uint8Array<ArrayBuffer>): boolean {
    if (!this.analyser) return false;
    this.analyser.getByteFrequencyData(out);
    return true;
  }

  public getTimeDomainData(out: Uint8Array<ArrayBuffer>): boolean {
    if (!this.analyser) return false;
    this.analyser.getByteTimeDomainData(out);
    return true;
  }
}
