import React from 'react';
import {
  computeAutoHeadroomDb,
  computeReplayGainDb,
  diagnoseBitPerfect,
  EQ_PRESETS,
  getActiveFreqs,
  interpolatePresetTo31,
  type Bs2bPreset,
  type DspSettings,
  type EqBandCount,
  type ReplayGainMode,
} from '../audio/phazorWebEngine';
import type { KoralTrack } from '../core/types';
import type { UiSkinConfig } from '../core/uiIdentity';
import { CheckCircle2, AlertTriangle, RotateCcw, Sliders, Headphones, Volume2 } from 'lucide-react';

interface DspRackPanelProps {
  dsp: DspSettings;
  onChange: (next: DspSettings) => void;
  currentTrack: KoralTrack | null;
  skin: UiSkinConfig;
  crossfadeActive: boolean;
}

function formatFreq(hz: number): string {
  if (hz >= 1000) return `${(hz / 1000).toFixed(hz % 1000 === 0 ? 0 : 1)}k`;
  return String(Math.round(hz));
}

export const DspRackPanel: React.FC<DspRackPanelProps> = ({
  dsp,
  onChange,
  currentTrack,
  skin,
  crossfadeActive,
}) => {
  const freqs = getActiveFreqs(dsp.bandCount);
  const headroomDb = dsp.eqEnabled && dsp.autoHeadroom ? computeAutoHeadroomDb(dsp.gainsDb, freqs.length) : 0;
  const rgEffectiveDb = computeReplayGainDb(dsp, currentTrack);
  const diag = diagnoseBitPerfect(dsp, crossfadeActive);

  const handleBandGain = (index: number, db: number) => {
    const nextGains = [...dsp.gainsDb];
    nextGains[index] = db;
    onChange({ ...dsp, gainsDb: nextGains });
  };

  const applyPreset = (gains10: number[]) => {
    const interpolated = interpolatePresetTo31(gains10);
    onChange({
      ...dsp,
      eqEnabled: true,
      gainsDb: interpolated,
    });
  };

  const setBandCount = (count: EqBandCount) => {
    onChange({ ...dsp, bandCount: count });
  };

  const panelStyle: React.CSSProperties = {
    backgroundColor: skin.panelBgHex,
    borderRadius: `${skin.cornerRadiusPx}px`,
    borderColor: skin.darkMode ? 'rgba(255,255,255,0.1)' : 'rgba(15,23,42,0.12)',
  };

  return (
    <div className="space-y-4">
      {/* Bit-Perfect Diagnostics Banner */}
      <div className="border p-4 flex flex-wrap items-center justify-between gap-3" style={panelStyle}>
        <div className="flex items-center gap-3">
          {diag.isBitPerfect ? (
            <CheckCircle2 className="w-5 h-5 text-emerald-400 shrink-0" />
          ) : (
            <AlertTriangle className="w-5 h-5 text-amber-400 shrink-0" />
          )}
          <div>
            <div className="text-sm font-semibold">
              {diag.isBitPerfect ? 'Bit-Perfect Direct Path Active' : 'DSP Processing Active (Non-Bit-Perfect)'}
            </div>
            <div className="text-xs" style={{ color: skin.mutedTextHex }}>
              {diag.isBitPerfect
                ? 'Unity volume (100%), EQ bypassed, BS2B off, ReplayGain off, 1.00x speed.'
                : diag.reasons.join(' · ')}
            </div>
          </div>
        </div>
        {!diag.isBitPerfect && (
          <button
            type="button"
            onClick={() =>
              onChange({
                ...dsp,
                eqEnabled: false,
                bs2bPreset: 'Off',
                rgMode: 'Off',
                volume: 1.0,
                speed: 1.0,
                balance: 0,
              })
            }
            className="px-3 py-1.5 text-xs font-medium rounded-md border border-current/20 hover:bg-white/5 transition"
          >
            Engage Bit-Perfect Bypass
          </button>
        )}
      </div>

      {/* Parametric EQ Rack */}
      <div className="border p-4 space-y-4" style={panelStyle}>
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div className="flex items-center gap-2.5">
            <Sliders className="w-4 h-4" style={{ color: skin.accentHex }} />
            <h2 className="text-sm font-semibold tracking-tight">
              {dsp.bandCount}-Band ISO Parametric Equalizer
            </h2>
            <span
              className="text-[11px] px-2 py-0.5 rounded font-mono"
              style={{ backgroundColor: `${skin.accentHex}22`, color: skin.accentHex }}
            >
              Q={dsp.bandCount === 31 ? '4.318' : '1.414'}
            </span>
          </div>

          <div className="flex flex-wrap items-center gap-2">
            {([10, 15, 31] as EqBandCount[]).map((cnt) => (
              <button
                key={cnt}
                type="button"
                onClick={() => setBandCount(cnt)}
                className="px-2.5 py-1 text-xs font-medium rounded border transition"
                style={{
                  borderColor: dsp.bandCount === cnt ? skin.accentHex : 'rgba(148,163,184,0.25)',
                  backgroundColor: dsp.bandCount === cnt ? `${skin.accentHex}25` : 'transparent',
                  color: dsp.bandCount === cnt ? skin.accentHex : skin.mutedTextHex,
                }}
              >
                {cnt}B
              </button>
            ))}

            <label className="flex items-center gap-2 text-xs ml-2 cursor-pointer">
              <input
                type="checkbox"
                checked={dsp.eqEnabled}
                onChange={(e) => onChange({ ...dsp, eqEnabled: e.target.checked })}
                className="accent-blue-500"
              />
              <span>Enabled</span>
            </label>

            <button
              type="button"
              onClick={() =>
                onChange({
                  ...dsp,
                  gainsDb: new Array(31).fill(0),
                  preampDb: 0,
                })
              }
              className="inline-flex items-center gap-1 px-2.5 py-1 text-xs rounded border border-current/20 hover:bg-white/5"
            >
              <RotateCcw className="w-3 h-3" />
              Flat
            </button>
          </div>
        </div>

        {/* Presets + Auto-headroom */}
        <div className="flex flex-wrap items-center justify-between gap-3 text-xs">
          <div className="flex items-center gap-2">
            <span style={{ color: skin.mutedTextHex }}>16 Studio Presets:</span>
            <select
              onChange={(e) => {
                const p = EQ_PRESETS.find((item) => item.id === e.target.value);
                if (p) applyPreset(p.gains10);
              }}
              defaultValue=""
              className="px-2.5 py-1.5 rounded border bg-transparent text-xs outline-none"
              style={{ borderColor: 'rgba(148,163,184,0.3)', color: skin.textHex }}
            >
              <option value="" disabled className="bg-slate-900">
                Select EQ preset...
              </option>
              {EQ_PRESETS.map((p) => (
                <option key={p.id} value={p.id} className="bg-slate-900 text-slate-100">
                  {p.name}
                </option>
              ))}
            </select>
          </div>

          <div className="flex flex-wrap items-center gap-4">
            <label className="flex items-center gap-1.5 cursor-pointer">
              <input
                type="checkbox"
                checked={dsp.autoHeadroom}
                onChange={(e) => onChange({ ...dsp, autoHeadroom: e.target.checked })}
              />
              <span>Auto-Headroom ({headroomDb.toFixed(1)} dB)</span>
            </label>
            <div className="flex items-center gap-2">
              <span style={{ color: skin.mutedTextHex }}>Preamp: {dsp.preampDb.toFixed(1)} dB</span>
              <input
                type="range"
                min={-12}
                max={12}
                step={0.5}
                value={dsp.preampDb}
                onChange={(e) => onChange({ ...dsp, preampDb: Number.parseFloat(e.target.value) })}
                className="w-24 accent-blue-500"
              />
            </div>
          </div>
        </div>

        {/* EQ Sliders Grid */}
        <div className="overflow-x-auto pb-2">
          <div
            className="grid gap-1.5 min-w-[620px]"
            style={{ gridTemplateColumns: `repeat(${freqs.length}, minmax(0, 1fr))` }}
          >
            {freqs.map((hz, i) => {
              const g = dsp.gainsDb[i] ?? 0;
              return (
                <div key={hz} className="flex flex-col items-center gap-1.5 py-2 px-0.5 rounded bg-black/15">
                  <span className="text-[10px] font-mono tabular-nums" style={{ color: g !== 0 ? skin.accentHex : skin.mutedTextHex }}>
                    {g > 0 ? `+${g.toFixed(1)}` : g.toFixed(1)}
                  </span>
                  <div className="h-32 flex items-center justify-center">
                    <input
                      type="range"
                      min={-12}
                      max={12}
                      step={0.5}
                      value={g}
                      onChange={(e) => handleBandGain(i, Number.parseFloat(e.target.value))}
                      className="w-28 -rotate-90 origin-center accent-blue-500 cursor-pointer"
                      aria-label={`${hz} Hz gain`}
                    />
                  </div>
                  <span className="text-[10px] font-mono" style={{ color: skin.mutedTextHex }}>
                    {formatFreq(hz)}
                  </span>
                </div>
              );
            })}
          </div>
        </div>
      </div>

      {/* ReplayGain 2.0 + BS2B Crossfeed + Output Dynamics */}
      <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
        {/* ReplayGain 2.0 */}
        <div className="border p-4 space-y-3" style={panelStyle}>
          <div className="flex items-center justify-between">
            <div className="flex items-center gap-2">
              <Volume2 className="w-4 h-4" style={{ color: skin.accentHex }} />
              <h3 className="text-sm font-semibold">ReplayGain 2.0 (EBU R128)</h3>
            </div>
            <span className="text-xs font-mono" style={{ color: skin.accentHex }}>
              {rgEffectiveDb >= 0 ? `+${rgEffectiveDb.toFixed(2)}` : rgEffectiveDb.toFixed(2)} dB
            </span>
          </div>

          <div className="grid grid-cols-4 gap-1.5">
            {(['Off', 'Track', 'Album', 'Auto'] as ReplayGainMode[]).map((mode) => (
              <button
                key={mode}
                type="button"
                onClick={() => onChange({ ...dsp, rgMode: mode })}
                className="py-1.5 text-xs font-medium rounded border transition"
                style={{
                  borderColor: dsp.rgMode === mode ? skin.accentHex : 'rgba(148,163,184,0.2)',
                  backgroundColor: dsp.rgMode === mode ? `${skin.accentHex}24` : 'transparent',
                  color: dsp.rgMode === mode ? skin.accentHex : skin.mutedTextHex,
                }}
              >
                {mode}
              </button>
            ))}
          </div>

          <div className="space-y-2 text-xs">
            <div className="flex items-center justify-between">
              <span style={{ color: skin.mutedTextHex }}>Target Loudness: {dsp.targetLufs} LUFS</span>
              <input
                type="range"
                min={-23}
                max={-11}
                step={1}
                value={dsp.targetLufs}
                onChange={(e) => onChange({ ...dsp, targetLufs: Number.parseInt(e.target.value, 10) })}
                className="w-32"
              />
            </div>
            <label className="flex items-center gap-2 cursor-pointer">
              <input
                type="checkbox"
                checked={dsp.softLimiter}
                onChange={(e) => onChange({ ...dsp, softLimiter: e.target.checked })}
              />
              <span>True Peak Soft Limiter (-1.0 dBTP anti-clip)</span>
            </label>
          </div>
        </div>

        {/* BS2B Binaural Crossfeed & Pitch/Speed */}
        <div className="border p-4 space-y-3" style={panelStyle}>
          <div className="flex items-center gap-2">
            <Headphones className="w-4 h-4" style={{ color: skin.accentHex }} />
            <h3 className="text-sm font-semibold">BS2B Headphone Crossfeed & Transport DSP</h3>
          </div>

          <div className="grid grid-cols-4 gap-1.5">
            {(['Off', 'Default', 'CMoy', 'JMeier'] as Bs2bPreset[]).map((preset) => (
              <button
                key={preset}
                type="button"
                onClick={() => onChange({ ...dsp, bs2bPreset: preset })}
                className="py-1.5 text-xs font-medium rounded border transition"
                style={{
                  borderColor: dsp.bs2bPreset === preset ? skin.accentHex : 'rgba(148,163,184,0.2)',
                  backgroundColor: dsp.bs2bPreset === preset ? `${skin.accentHex}24` : 'transparent',
                  color: dsp.bs2bPreset === preset ? skin.accentHex : skin.mutedTextHex,
                }}
              >
                {preset}
              </button>
            ))}
          </div>

          <div className="space-y-2 text-xs">
            <div className="flex items-center justify-between">
              <span style={{ color: skin.mutedTextHex }}>Speed: {dsp.speed.toFixed(2)}x</span>
              <input
                type="range"
                min={0.5}
                max={1.5}
                step={0.05}
                value={dsp.speed}
                onChange={(e) => onChange({ ...dsp, speed: Number.parseFloat(e.target.value) })}
                className="w-36"
              />
            </div>
            <div className="flex items-center justify-between">
              <span style={{ color: skin.mutedTextHex }}>
                Stereo Balance: {dsp.balance === 0 ? 'Center' : dsp.balance < 0 ? `L ${Math.abs(Math.round(dsp.balance * 100))}%` : `R ${Math.round(dsp.balance * 100)}%`}
              </span>
              <input
                type="range"
                min={-1}
                max={1}
                step={0.05}
                value={dsp.balance}
                onChange={(e) => onChange({ ...dsp, balance: Number.parseFloat(e.target.value) })}
                className="w-36"
              />
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};
