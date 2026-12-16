import React, { useMemo, useState } from 'react';
import {
  evalCurveGain,
  planTransition,
  type TransitionConfig,
  type TransitionCurveKind,
  type TransitionMode,
  type TransitionProfile,
} from '../core/transitionEngine';
import { activeLyricAt, kanaToRomaji, parseCueSheet, parseLrcDocument } from '../core/parsers';
import type { KoralTrack } from '../core/types';
import type { UiSkinConfig } from '../core/uiIdentity';
import { GitCompare, Music2, FileText } from 'lucide-react';

interface TransitionsLyricsPanelProps {
  tracks: KoralTrack[];
  currentIndex: number;
  positionMs: number;
  transitionCfg: TransitionConfig;
  onTransitionCfgChange: (next: TransitionConfig) => void;
  onUpdateTrackLyricsOffset: (trackId: string, deltaMs: number) => void;
  skin: UiSkinConfig;
}

const SAMPLE_CUE = `REM GENRE "Electronic"
REM DATE 2013
CATALOG 0888837168618
PERFORMER "Daft Punk"
TITLE "Random Access Memories (CUE Split)"
FILE "Random_Access_Memories_24bit.flac" WAVE
  TRACK 11 AUDIO
    TITLE "Doing It Right"
    PERFORMER "Daft Punk · Panda Bear"
    INDEX 01 00:00:00
  TRACK 12 AUDIO
    TITLE "Fragments of Time"
    PERFORMER "Daft Punk · Todd Edwards"
    INDEX 00 04:11:10
    INDEX 01 04:13:00
  TRACK 13 AUDIO
    TITLE "Doin' It Right (Reprise)"
    INDEX 01 08:52:45`;

export const TransitionsLyricsPanel: React.FC<TransitionsLyricsPanelProps> = ({
  tracks,
  currentIndex,
  positionMs,
  transitionCfg,
  onTransitionCfgChange,
  onUpdateTrackLyricsOffset,
  skin,
}) => {
  const [romajiEnabled, setRomajiEnabled] = useState(false);
  const [cueInput, setCueInput] = useState(SAMPLE_CUE);

  const currentTrack = tracks[currentIndex] ?? tracks[0];
  const nextTrack = tracks[(currentIndex + 1) % tracks.length] ?? currentTrack;

  const plan = useMemo(
    () => planTransition(currentTrack, nextTrack, transitionCfg),
    [currentTrack, nextTrack, transitionCfg]
  );

  const lrcDoc = useMemo(() => parseLrcDocument(currentTrack.lyricsRaw), [currentTrack.lyricsRaw]);
  const lyricCursor = useMemo(
    () => activeLyricAt(lrcDoc, positionMs, currentTrack.lyricOffsetMs),
    [lrcDoc, positionMs, currentTrack.lyricOffsetMs]
  );
  const parsedCue = useMemo(() => parseCueSheet(cueInput, 720000), [cueInput]);

  const curvePoints = useMemo(() => {
    const outPts: string[] = [];
    const inPts: string[] = [];
    const steps = 40;
    for (let i = 0; i <= steps; i++) {
      const t = i / steps;
      const x = t * 260;
      const yOut = 80 - evalCurveGain(plan.outCurve, t, transitionCfg.curvePower, false) * 68;
      const yIn = 80 - evalCurveGain(plan.inCurve, t, transitionCfg.curvePower, true) * 68;
      outPts.push(`${x.toFixed(1)},${yOut.toFixed(1)}`);
      inPts.push(`${x.toFixed(1)},${yIn.toFixed(1)}`);
    }
    return { outPts: outPts.join(' '), inPts: inPts.join(' ') };
  }, [plan.outCurve, plan.inCurve, transitionCfg.curvePower]);

  const panelStyle: React.CSSProperties = {
    backgroundColor: skin.panelBgHex,
    borderRadius: `${skin.cornerRadiusPx}px`,
    borderColor: skin.darkMode ? 'rgba(255,255,255,0.1)' : 'rgba(15,23,42,0.12)',
  };

  return (
    <div className="grid grid-cols-1 lg:grid-cols-2 gap-4">
      {/* Adaptive Transition Engine */}
      <div className="border p-4 space-y-4" style={panelStyle}>
        <div className="flex items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <GitCompare className="w-4 h-4" style={{ color: skin.accentHex }} />
            <h2 className="text-sm font-semibold">Adaptive Transition Engine</h2>
          </div>
          <span className="text-[11px] font-mono px-2 py-0.5 rounded bg-black/25">
            {plan.shouldCrossfade ? `${plan.overlapMs} ms overlap` : 'Pure Gapless'}
          </span>
        </div>

        <div className="grid grid-cols-2 sm:grid-cols-3 gap-2 text-xs">
          <div>
            <label className="block mb-1 opacity-75">Mode</label>
            <select
              value={transitionCfg.mode}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, mode: e.target.value as TransitionMode })}
              className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
            >
              {(['Off', 'Fixed', 'Adaptive', 'Intelligent', 'Custom'] as TransitionMode[]).map((m) => (
                <option key={m} value={m} className="bg-slate-900 text-slate-100">
                  {m}
                </option>
              ))}
            </select>
          </div>

          <div>
            <label className="block mb-1 opacity-75">Curve</label>
            <select
              value={transitionCfg.curve}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, curve: e.target.value as TransitionCurveKind })}
              className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
            >
              {(['EqualPower', 'Linear', 'SCurve', 'Exponential', 'Logarithmic', 'Cosine', 'Smoothstep', 'Asymmetric'] as TransitionCurveKind[]).map((c) => (
                <option key={c} value={c} className="bg-slate-900 text-slate-100">
                  {c}
                </option>
              ))}
            </select>
          </div>

          <div>
            <label className="block mb-1 opacity-75">Profile</label>
            <select
              value={transitionCfg.profile}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, profile: e.target.value as TransitionProfile })}
              className="w-full px-2 py-1.5 rounded border border-current/20 bg-transparent"
            >
              {(['ClassicAlbum', 'DjContinuous', 'Energetic', 'AmbientRelaxed', 'VoicePodcast'] as TransitionProfile[]).map((p) => (
                <option key={p} value={p} className="bg-slate-900 text-slate-100">
                  {p}
                </option>
              ))}
            </select>
          </div>
        </div>

        <div className="flex flex-wrap gap-3 text-xs">
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="checkbox"
              checked={transitionCfg.respectAlbums}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, respectAlbums: e.target.checked })}
            />
            <span>Respect album sequence</span>
          </label>
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="checkbox"
              checked={transitionCfg.lowSpecDevice}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, lowSpecDevice: e.target.checked })}
            />
            <span>Low-Spec (&le;4s cap, 2s ring)</span>
          </label>
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="checkbox"
              checked={transitionCfg.avoidVocalOverlap}
              onChange={(e) => onTransitionCfgChange({ ...transitionCfg, avoidVocalOverlap: e.target.checked })}
            />
            <span>Avoid vocal bleed</span>
          </label>
        </div>

        {/* SVG Transition Curve Preview */}
        <div className="p-3 rounded-lg bg-black/25 space-y-2">
          <div className="text-[11px] flex justify-between" style={{ color: skin.mutedTextHex }}>
            <span>Outgoing: {currentTrack.title} ({plan.outCurve})</span>
            <span>Incoming: {nextTrack.title} ({plan.inCurve})</span>
          </div>
          <svg viewBox="0 0 260 88" className="w-full h-24">
            <line x1="0" y1="80" x2="260" y2="80" stroke="rgba(148,163,184,0.2)" />
            <polyline fill="none" stroke="#f59e0b" strokeWidth="2" points={curvePoints.outPts} />
            <polyline fill="none" stroke={skin.accentHex} strokeWidth="2.5" points={curvePoints.inPts} />
          </svg>
          <div className="text-xs space-y-1">
            <div><span className="font-medium">Decision:</span> {plan.reason}</div>
            <div className="text-[11px]" style={{ color: skin.mutedTextHex }}>
              Trim outro: {plan.trimOutroSilenceMs}ms · Skip intro: {plan.skipIntroSilenceMs}ms · LUFS match: {plan.loudnessMatchApplied ? `${plan.outGainCompDb.toFixed(1)} / ${plan.inGainCompDb.toFixed(1)} dB` : 'Matched'} · RAM budget: {plan.ramOverheadKb} KB
            </div>
          </div>
        </div>
      </div>

      {/* Synced Lyrics (.lrc / .elrc / .srlc) + CUE Sheet Inspector */}
      <div className="space-y-4">
        <div className="border p-4 space-y-3" style={panelStyle}>
          <div className="flex flex-wrap items-center justify-between gap-2">
            <div className="flex items-center gap-2">
              <Music2 className="w-4 h-4" style={{ color: skin.accentHex }} />
              <h2 className="text-sm font-semibold">Synced Lyrics ({lrcDoc.format})</h2>
            </div>
            <div className="flex items-center gap-1.5 text-xs">
              <button
                type="button"
                onClick={() => onUpdateTrackLyricsOffset(currentTrack.id, -100)}
                className="px-2 py-1 rounded border border-current/20 hover:bg-white/5"
              >
                -100ms
              </button>
              <span className="font-mono text-[11px] px-1">
                {currentTrack.lyricOffsetMs >= 0 ? `+${currentTrack.lyricOffsetMs}` : currentTrack.lyricOffsetMs}ms
              </span>
              <button
                type="button"
                onClick={() => onUpdateTrackLyricsOffset(currentTrack.id, 100)}
                className="px-2 py-1 rounded border border-current/20 hover:bg-white/5"
              >
                +100ms
              </button>
              <button
                type="button"
                onClick={() => setRomajiEnabled((v) => !v)}
                className="px-2 py-1 rounded border border-current/20 ml-1"
                style={romajiEnabled ? { borderColor: skin.accentHex, color: skin.accentHex } : undefined}
              >
                Romaji
              </button>
            </div>
          </div>

          <div className="max-h-48 overflow-y-auto space-y-1.5 pr-1">
            {lrcDoc.lines.map((line, i) => {
              const active = i === lyricCursor.lineIndex;
              const displayLine = romajiEnabled ? kanaToRomaji(line.plainText) : line.plainText;
              return (
                <div
                  key={`${line.startMs}-${i}`}
                  className="px-2.5 py-1.5 rounded text-sm transition-all"
                  style={{
                    backgroundColor: active ? `${skin.accentHex}22` : 'transparent',
                    color: active ? skin.textHex : skin.mutedTextHex,
                    fontWeight: active ? 600 : 400,
                  }}
                >
                  {line.words.length > 0 ? (
                    <span>
                      {line.words.map((w, wi) => {
                        const wordActive = active && wi <= lyricCursor.wordIndex;
                        return (
                          <span
                            key={wi}
                            style={{ color: wordActive ? skin.accentHex : undefined }}
                          >
                            {romajiEnabled ? kanaToRomaji(w.text) : w.text}
                          </span>
                        );
                      })}
                    </span>
                  ) : (
                    displayLine
                  )}
                </div>
              );
            })}
          </div>
        </div>

        {/* CUE Sheet Parser */}
        <div className="border p-4 space-y-2.5" style={panelStyle}>
          <div className="flex items-center justify-between">
            <div className="flex items-center gap-2">
              <FileText className="w-4 h-4" style={{ color: skin.accentHex }} />
              <h3 className="text-sm font-semibold">CUE Sheet Subtrack Parser (75 fps Red Book)</h3>
            </div>
            <span className="text-[11px]" style={{ color: skin.mutedTextHex }}>
              {parsedCue.tracks.length} tracks parsed
            </span>
          </div>
          <textarea
            value={cueInput}
            onChange={(e) => setCueInput(e.target.value)}
            rows={4}
            className="w-full p-2 rounded bg-black/25 border border-current/15 text-[11px] font-mono outline-none"
          />
          <div className="space-y-1 text-xs">
            {parsedCue.tracks.map((tr) => (
              <div key={tr.trackNumber} className="flex items-center justify-between px-2 py-1 rounded bg-black/15">
                <span>
                  #{String(tr.trackNumber).padStart(2, '0')} · {tr.title} ({tr.performer})
                </span>
                <span className="font-mono text-[11px]" style={{ color: skin.mutedTextHex }}>
                  {(tr.index01Ms / 1000).toFixed(2)}s &rarr; {(tr.endMs / 1000).toFixed(2)}s
                </span>
              </div>
            ))}
          </div>
        </div>
      </div>
    </div>
  );
};
