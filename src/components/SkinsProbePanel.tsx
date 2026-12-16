import React, { useState } from 'react';
import {
  BUILTIN_IDENTITIES,
  combineSkins,
  deserializeKskin,
  serializeKskin,
  type EmblemId,
  type UiSkinConfig,
} from '../core/uiIdentity';
import { CODEC_CAPABILITIES, probeMagicHeader, type MediaProbeResult } from '../core/codecRegistry';
import { EmblemCanvas } from './EmblemCanvas';
import { Palette, Cpu, Upload, Check } from 'lucide-react';

interface SkinsProbePanelProps {
  skin: UiSkinConfig;
  onSelectSkin: (next: UiSkinConfig) => void;
}

export const SkinsProbePanel: React.FC<SkinsProbePanelProps> = ({ skin, onSelectSkin }) => {
  const [layoutSrcId, setLayoutSrcId] = useState(skin.id === 'custom_mix' ? 'studio_dark' : skin.id);
  const [paletteSrcId, setPaletteSrcId] = useState(skin.id === 'custom_mix' ? 'oled_zero' : skin.id);
  const [emblemOverride, setEmblemOverride] = useState<EmblemId>(skin.vectorEmblem);
  const [kskinText, setKskinText] = useState(() => serializeKskin(skin));
  const [probeResult, setProbeResult] = useState<{ filename: string; bytes: number; result: MediaProbeResult } | null>(null);

  const panelStyle: React.CSSProperties = {
    backgroundColor: skin.panelBgHex,
    borderRadius: `${skin.cornerRadiusPx}px`,
    borderColor: skin.darkMode ? 'rgba(255,255,255,0.1)' : 'rgba(15,23,42,0.12)',
  };

  const handleApplyMix = () => {
    const layoutSrc = BUILTIN_IDENTITIES.find((s) => s.id === layoutSrcId) ?? BUILTIN_IDENTITIES[0];
    const paletteSrc = BUILTIN_IDENTITIES.find((s) => s.id === paletteSrcId) ?? BUILTIN_IDENTITIES[0];
    const mixed = combineSkins(layoutSrc, paletteSrc, layoutSrc, `${layoutSrc.name} × ${paletteSrc.name}`, emblemOverride);
    onSelectSkin(mixed);
    setKskinText(serializeKskin(mixed));
  };

  const handleProbeFile = async (file: File) => {
    const slice = await file.slice(0, 4096).arrayBuffer();
    const res = probeMagicHeader(new Uint8Array(slice), file.name);
    setProbeResult({ filename: file.name, bytes: file.size, result: res });
  };

  return (
    <div className="space-y-4">
      {/* 7 Built-in UI Identities */}
      <div className="border p-4 space-y-3" style={panelStyle}>
        <div className="flex items-center justify-between">
          <div className="flex items-center gap-2">
            <Palette className="w-4 h-4" style={{ color: skin.accentHex }} />
            <h2 className="text-sm font-semibold">Koral .kskin UI Identities (7 Built-in Presets)</h2>
          </div>
          <span className="text-xs" style={{ color: skin.mutedTextHex }}>
            Material: {skin.surfaceMaterial} · Nav: {skin.navPosition}
          </span>
        </div>

        <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-3 xl:grid-cols-4 gap-2.5">
          {BUILTIN_IDENTITIES.map((item) => {
            const active = skin.id === item.id;
            return (
              <button
                key={item.id}
                type="button"
                onClick={() => {
                  onSelectSkin(item);
                  setKskinText(serializeKskin(item));
                  setEmblemOverride(item.vectorEmblem);
                }}
                className="text-left p-3 rounded-lg border transition flex items-center gap-3"
                style={{
                  backgroundColor: item.surfaceBgHex,
                  color: item.textHex,
                  borderColor: active ? item.accentHex : 'rgba(148,163,184,0.2)',
                  boxShadow: active ? `0 0 0 1px ${item.accentHex}` : undefined,
                }}
              >
                <EmblemCanvas emblemId={item.vectorEmblem} accentHex={item.accentHex} size={36} />
                <div className="min-w-0 flex-1">
                  <div className="text-xs font-semibold truncate">{item.name}</div>
                  <div className="text-[11px] opacity-70 truncate">
                    {item.surfaceMaterial} · {item.spectrumMode}
                  </div>
                </div>
                {active && <Check className="w-4 h-4 shrink-0" style={{ color: item.accentHex }} />}
              </button>
            );
          })}
        </div>

        {/* Mix & Match Combiner + .kskin Import/Export */}
        <div className="grid grid-cols-1 lg:grid-cols-2 gap-4 pt-2">
          <div className="p-3 rounded-lg bg-black/20 space-y-2.5 text-xs">
            <div className="font-semibold">Mix-and-Match Skin Combiner</div>
            <div className="grid grid-cols-3 gap-2">
              <div>
                <label className="block mb-1 opacity-75">Layout</label>
                <select
                  value={layoutSrcId}
                  onChange={(e) => setLayoutSrcId(e.target.value)}
                  className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
                >
                  {BUILTIN_IDENTITIES.map((s) => (
                    <option key={s.id} value={s.id} className="bg-slate-900 text-slate-100">
                      {s.name}
                    </option>
                  ))}
                </select>
              </div>
              <div>
                <label className="block mb-1 opacity-75">Palette</label>
                <select
                  value={paletteSrcId}
                  onChange={(e) => setPaletteSrcId(e.target.value)}
                  className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
                >
                  {BUILTIN_IDENTITIES.map((s) => (
                    <option key={s.id} value={s.id} className="bg-slate-900 text-slate-100">
                      {s.name}
                    </option>
                  ))}
                </select>
              </div>
              <div>
                <label className="block mb-1 opacity-75">Emblem</label>
                <select
                  value={emblemOverride}
                  onChange={(e) => setEmblemOverride(e.target.value as EmblemId)}
                  className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
                >
                  <option value="resonance_prism" className="bg-slate-900 text-slate-100">Resonance Prism</option>
                  <option value="vinyl_disc" className="bg-slate-900 text-slate-100">Vinyl Disc</option>
                  <option value="spectrum_bars" className="bg-slate-900 text-slate-100">Spectrum Bars</option>
                  <option value="waveform_badge" className="bg-slate-900 text-slate-100">Waveform Badge</option>
                  <option value="none" className="bg-slate-900 text-slate-100">None</option>
                </select>
              </div>
            </div>
            <button
              type="button"
              onClick={handleApplyMix}
              className="px-3 py-1.5 rounded font-medium text-white"
              style={{ backgroundColor: skin.accentHex }}
            >
              Combine &amp; Apply Custom Skin
            </button>
          </div>

          <div className="p-3 rounded-lg bg-black/20 space-y-2 text-xs">
            <div className="flex items-center justify-between">
              <span className="font-semibold">Portable .kskin Definition</span>
              <button
                type="button"
                onClick={() => onSelectSkin(deserializeKskin(kskinText))}
                className="px-2.5 py-1 rounded border border-current/25 hover:bg-white/5"
              >
                Apply .kskin Text
              </button>
            </div>
            <textarea
              value={kskinText}
              onChange={(e) => setKskinText(e.target.value)}
              rows={4}
              className="w-full p-2 rounded bg-black/30 border border-current/15 font-mono text-[11px] outline-none"
            />
          </div>
        </div>
      </div>

      {/* Magic-Header Codec Probe & Registry */}
      <div className="border p-4 space-y-3" style={panelStyle}>
        <div className="flex flex-wrap items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <Cpu className="w-4 h-4" style={{ color: skin.accentHex }} />
            <h3 className="text-sm font-semibold">Codec Registry &amp; Magic-Header Probe</h3>
          </div>
          <label className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded border border-current/25 cursor-pointer hover:bg-white/5">
            <Upload className="w-3.5 h-3.5" />
            <span>Probe Local Audio File</span>
            <input
              type="file"
              className="hidden"
              onChange={(e) => {
                const f = e.target.files?.[0];
                if (f) void handleProbeFile(f);
              }}
            />
          </label>
        </div>

        {probeResult && (
          <div className="p-3 rounded-lg bg-black/25 text-xs grid grid-cols-2 sm:grid-cols-5 gap-2">
            <div>
              <div className="opacity-65">File</div>
              <div className="font-semibold truncate">{probeResult.filename}</div>
            </div>
            <div>
              <div className="opacity-65">Container</div>
              <div className="font-semibold">{probeResult.result.containerName}</div>
            </div>
            <div>
              <div className="opacity-65">Codec</div>
              <div className="font-semibold">{probeResult.result.codecName}</div>
            </div>
            <div>
              <div className="opacity-65">Stream</div>
              <div className="font-semibold">
                {probeResult.result.lossless ? 'Lossless' : 'Lossy'} ·{' '}
                {probeResult.result.multichannelCapable ? 'Multichannel' : 'Stereo'}
              </div>
            </div>
            <div>
              <div className="opacity-65">Decoder Path</div>
              <div className="font-semibold" style={{ color: skin.accentHex }}>
                {probeResult.result.recommendedBackend}
              </div>
            </div>
          </div>
        )}

        <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-3 gap-2 max-h-64 overflow-y-auto pr-1 text-xs">
          {CODEC_CAPABILITIES.map((c) => (
            <div key={c.id} className="p-2.5 rounded bg-black/15 border border-current/10 flex items-center justify-between gap-2">
              <div className="min-w-0">
                <div className="font-medium truncate">{c.displayName}</div>
                <div className="text-[11px] opacity-65">
                  {c.defaultContainer} · up to {c.maxChannels}ch
                </div>
              </div>
              <span
                className="text-[10px] px-1.5 py-0.5 rounded font-mono shrink-0"
                style={{
                  backgroundColor: c.webPlayable ? 'rgba(16,185,129,0.18)' : 'rgba(148,163,184,0.18)',
                  color: c.webPlayable ? '#34d399' : skin.mutedTextHex,
                }}
              >
                {c.webPlayable ? 'WEB AUDIO' : 'NATIVE ONLY'}
              </span>
            </div>
          ))}
        </div>
      </div>
    </div>
  );
};
