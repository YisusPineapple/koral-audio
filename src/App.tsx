import React, { useEffect, useMemo, useRef, useState } from 'react';
import {
  PhazorWebEngine,
  diagnoseBitPerfect,
  type DspSettings,
} from './audio/phazorWebEngine';
import { classifyTrackQuality, probeMagicHeader } from './core/codecRegistry';
import { DEFAULT_TRANSITION_CONFIG, planTransition, type TransitionConfig } from './core/transitionEngine';
import { DEMO_TRACKS, type KoralTrack } from './core/types';
import { presetById, type UiSkinConfig } from './core/uiIdentity';
import { DspRackPanel } from './components/DspRackPanel';
import { EmblemCanvas } from './components/EmblemCanvas';
import { SkinsProbePanel } from './components/SkinsProbePanel';
import { SpectrumVisualizer } from './components/SpectrumVisualizer';
import { TransitionsLyricsPanel } from './components/TransitionsLyricsPanel';
import {
  Play,
  Pause,
  SkipBack,
  SkipForward,
  Shuffle,
  Repeat,
  Heart,
  FolderOpen,
  Sliders,
  Disc3,
  GitCompare,
  Palette,
  Volume2,
  ShieldCheck,
} from 'lucide-react';

type ActiveTab = 'library' | 'dsp' | 'transitions' | 'skins';

function formatTime(ms: number): string {
  const totalSec = Math.max(0, Math.floor(ms / 1000));
  const m = Math.floor(totalSec / 60);
  const s = totalSec % 60;
  return `${m}:${String(s).padStart(2, '0')}`;
}

export function App() {
  const engineRef = useRef<PhazorWebEngine | null>(null);
  if (!engineRef.current) {
    engineRef.current = new PhazorWebEngine();
  }
  const engine = engineRef.current;

  const [skin, setSkin] = useState<UiSkinConfig>(() => presetById('studio_dark'));
  const [activeTab, setActiveTab] = useState<ActiveTab>('library');
  const [tracks, setTracks] = useState<KoralTrack[]>(DEMO_TRACKS);
  const [currentIndex, setCurrentIndex] = useState(0);
  const [isPlaying, setIsPlaying] = useState(false);
  const [positionMs, setPositionMs] = useState(0);
  const [shuffle, setShuffle] = useState(false);
  const [repeat, setRepeat] = useState(false);
  const [transitionCfg, setTransitionCfg] = useState<TransitionConfig>(DEFAULT_TRANSITION_CONFIG);

  const [dsp, setDsp] = useState<DspSettings>({
    eqEnabled: false,
    bandCount: 31,
    gainsDb: new Array(31).fill(0),
    preampDb: 0,
    autoHeadroom: true,
    rgMode: 'Auto',
    targetLufs: -18,
    rgPreampDb: 0,
    softLimiter: true,
    bs2bPreset: 'Off',
    volume: 0.9,
    speed: 1.0,
    balance: 0,
  });

  const currentTrack = tracks[currentIndex] ?? tracks[0];
  const nextTrack = tracks[(currentIndex + 1) % tracks.length] ?? currentTrack;

  const transitionPlan = useMemo(
    () => planTransition(currentTrack, nextTrack, transitionCfg),
    [currentTrack, nextTrack, transitionCfg]
  );

  const bitPerfect = useMemo(
    () => diagnoseBitPerfect(dsp, transitionPlan.shouldCrossfade),
    [dsp, transitionPlan.shouldCrossfade]
  );

  useEffect(() => {
    engine.applyDsp(dsp, currentTrack);
  }, [engine, dsp, currentTrack]);

  useEffect(() => {
    engine.setOnEnded(() => {
      if (repeat) {
        void engine.play(currentTrack, dsp, 0);
        setIsPlaying(true);
        return;
      }
      const nextIdx = shuffle
        ? Math.floor(Math.random() * tracks.length)
        : (currentIndex + 1) % tracks.length;
      setCurrentIndex(nextIdx);
      setPositionMs(0);
      const upcoming = tracks[nextIdx];
      if (upcoming) {
        void engine.loadTrack(upcoming).then(() => engine.play(upcoming, dsp, 0));
        setIsPlaying(true);
      } else {
        setIsPlaying(false);
      }
    });
  }, [engine, repeat, shuffle, tracks, currentIndex, currentTrack, dsp]);

  useEffect(() => {
    if (!isPlaying) return;
    const id = window.setInterval(() => {
      setPositionMs(engine.getPositionSec(dsp.speed) * 1000);
    }, 100);
    return () => window.clearInterval(id);
  }, [isPlaying, engine, dsp.speed]);

  const selectAndPlayTrack = async (index: number, startPlay = true) => {
    const tr = tracks[index];
    if (!tr) return;
    engine.resetOffset();
    setCurrentIndex(index);
    setPositionMs(0);
    const loadedDur = await engine.loadTrack(tr);
    if (loadedDur > 0 && tr.objectUrl && Math.abs(tr.durationMs - loadedDur) > 500) {
      setTracks((prev) => prev.map((item, i) => (i === index ? { ...item, durationMs: loadedDur } : item)));
    }
    if (startPlay) {
      await engine.play(tr, dsp, 0);
      setIsPlaying(true);
    } else {
      setIsPlaying(false);
    }
  };

  const togglePlay = async () => {
    if (isPlaying) {
      engine.pause(dsp.speed);
      setIsPlaying(false);
    } else {
      await engine.play(currentTrack, dsp);
      setIsPlaying(true);
    }
  };

  const handleFilesSelected = async (fileList: FileList | null) => {
    if (!fileList || fileList.length === 0) return;
    const added: KoralTrack[] = [];
    for (const file of Array.from(fileList)) {
      if (!file.type.startsWith('audio/') && !/\.(flac|wav|mp3|ogg|opus|m4a|aac|webm)$/i.test(file.name)) {
        continue;
      }
      const head = new Uint8Array(await file.slice(0, 2048).arrayBuffer());
      const probe = probeMagicHeader(head, file.name);
      const url = URL.createObjectURL(file);
      const cleanName = file.name.replace(/\.[^/.]+$/, '');
      added.push({
        id: `local-${Date.now()}-${Math.random().toString(36).slice(2, 7)}`,
        title: cleanName,
        artist: 'Local Audio File',
        album: probe.containerName,
        genre: probe.codecName,
        date: String(new Date().getFullYear()),
        trackNumber: tracks.length + added.length + 1,
        discNumber: 1,
        durationMs: 180000,
        sampleRate: 48000,
        bitDepth: probe.lossless ? 24 : 16,
        channels: 2,
        bitrateKbps: probe.lossless ? 1411 : 320,
        codec: probe.codec,
        extension: file.name.includes('.') ? file.name.slice(file.name.lastIndexOf('.')) : '',
        fileSizeBytes: file.size,
        rgTrackGain: -2.0,
        rgTrackPeak: 0.96,
        rgAlbumGain: -2.0,
        rgAlbumPeak: 0.96,
        integratedLufs: -15.0,
        leadingSilenceMs: 50,
        trailingSilenceMs: 120,
        lowEnergyTailMs: 1200,
        abruptEnding: false,
        progressiveIntro: false,
        hasReverbTail: false,
        hasVocalsAtStart: false,
        hasVocalsAtEnd: false,
        isSpokenWord: false,
        precomputedBpm: 0,
        loved: false,
        lyricsRaw: `[ti:${cleanName}]\n[00:00.00]Playing local file via Phazor-NG Web Audio DSP`,
        lyricOffsetMs: 0,
        objectUrl: url,
      });
    }
    if (added.length > 0) {
      const startIdx = tracks.length;
      setTracks((prev) => [...prev, ...added]);
      void selectAndPlayTrack(startIdx, true);
    }
  };

  const toggleLove = (id: string) => {
    setTracks((prev) => prev.map((t) => (t.id === id ? { ...t, loved: !t.loved } : t)));
  };

  const updateLyricOffset = (id: string, deltaMs: number) => {
    setTracks((prev) =>
      prev.map((t) => (t.id === id ? { ...t, lyricOffsetMs: t.lyricOffsetMs + deltaMs } : t))
    );
  };

  const fontFamilyClass =
    skin.fontFamilyStyle === 'mono'
      ? 'font-mono'
      : skin.fontFamilyStyle === 'editorial'
        ? 'font-serif'
        : 'font-sans';

  const panelStyle: React.CSSProperties = {
    backgroundColor:
      skin.surfaceMaterial === 'liquid_glass'
        ? `${skin.panelBgHex}${Math.round(skin.surfaceOpacity * 255)
            .toString(16)
            .padStart(2, '0')}`
        : skin.panelBgHex,
    backdropFilter: skin.glassBlurPx > 0 ? `blur(${skin.glassBlurPx}px)` : undefined,
    borderRadius: `${skin.cornerRadiusPx}px`,
    borderColor: skin.darkMode ? 'rgba(255,255,255,0.1)' : 'rgba(15,23,42,0.12)',
    boxShadow:
      skin.surfaceMaterial === 'neo_tactile'
        ? '6px 6px 14px rgba(0,0,0,0.45), -3px -3px 10px rgba(255,255,255,0.03)'
        : undefined,
  };

  const qualityBadge = classifyTrackQuality(currentTrack);

  return (
    <div
      className={`min-h-screen flex flex-col ${fontFamilyClass}`}
      style={{
        backgroundColor: skin.surfaceBgHex,
        color: skin.textHex,
        fontSize: `${Math.round(14 * skin.fontScale)}px`,
      }}
      onDragOver={(e) => e.preventDefault()}
      onDrop={(e) => {
        e.preventDefault();
        void handleFilesSelected(e.dataTransfer.files);
      }}
    >
      {/* Top Studio Header */}
      <header
        className="border-b px-4 py-3 flex flex-wrap items-center justify-between gap-3 sticky top-0 z-20"
        style={{
          backgroundColor: skin.panelBgHex,
          borderColor: skin.darkMode ? 'rgba(255,255,255,0.08)' : 'rgba(15,23,42,0.1)',
        }}
      >
        <div className="flex items-center gap-3">
          <EmblemCanvas
            emblemId={skin.vectorEmblem}
            accentHex={skin.accentHex}
            size={38}
            spinning={isPlaying && skin.coverStyle === 'vinyl_spin'}
          />
          <div>
            <div className="flex items-center gap-2">
              <h1 className="text-base font-bold tracking-tight">Koral Audio</h1>
              <span
                className="text-[10px] font-mono px-1.5 py-0.5 rounded uppercase"
                style={{ backgroundColor: `${skin.accentHex}22`, color: skin.accentHex }}
              >
                Phazor-NG DSP
              </span>
            </div>
            <p className="text-[11px]" style={{ color: skin.mutedTextHex }}>
              100% Offline Audio Engine · {skin.name}
            </p>
          </div>
        </div>

        {/* Navigation Tabs */}
        <nav className="flex flex-wrap items-center gap-1.5">
          {(
            [
              { id: 'library', label: 'Player & Library', icon: Disc3 },
              { id: 'dsp', label: '31-Band EQ & DSP', icon: Sliders },
              { id: 'transitions', label: 'Transitions & Lyrics', icon: GitCompare },
              { id: 'skins', label: 'Skins & Codec Probe', icon: Palette },
            ] as const
          ).map((tab) => {
            const Icon = tab.icon;
            const active = activeTab === tab.id;
            return (
              <button
                key={tab.id}
                type="button"
                onClick={() => setActiveTab(tab.id)}
                className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded-md border transition"
                style={{
                  borderColor: active ? skin.accentHex : 'transparent',
                  backgroundColor: active ? `${skin.accentHex}24` : 'transparent',
                  color: active ? skin.accentHex : skin.mutedTextHex,
                }}
              >
                <Icon className="w-3.5 h-3.5" />
                <span>{tab.label}</span>
              </button>
            );
          })}
        </nav>
      </header>

      {/* Main Content */}
      <main className="flex-1 max-w-6xl w-full mx-auto p-4 space-y-4">
        {/* Now Playing Deck */}
        <section className="border p-4 space-y-3" style={panelStyle}>
          <div className="flex flex-wrap items-center justify-between gap-4">
            <div className="flex items-center gap-3.5 min-w-0">
              <div
                className="w-14 h-14 flex items-center justify-center shrink-0 border border-current/15 bg-black/25"
                style={{ borderRadius: `${Math.min(16, skin.cornerRadiusPx)}px` }}
              >
                <EmblemCanvas
                  emblemId={skin.vectorEmblem === 'none' ? 'resonance_prism' : skin.vectorEmblem}
                  accentHex={skin.accentHex}
                  size={40}
                  spinning={isPlaying}
                />
              </div>
              <div className="min-w-0">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="text-base font-semibold truncate">{currentTrack.title}</span>
                  {skin.showQualityBadges && (
                    <span
                      className="text-[10px] font-mono px-2 py-0.5 rounded font-semibold"
                      style={{ backgroundColor: `${skin.accentHex}24`, color: skin.accentHex }}
                    >
                      {qualityBadge.label} · {qualityBadge.techDetail}
                    </span>
                  )}
                </div>
                <div className="text-xs truncate" style={{ color: skin.mutedTextHex }}>
                  {currentTrack.artist} — {currentTrack.album}
                </div>
              </div>
            </div>

            {/* Quick Diagnostics + Local Import */}
            <div className="flex flex-wrap items-center gap-2">
              <button
                type="button"
                onClick={() => setActiveTab('dsp')}
                className="inline-flex items-center gap-1.5 px-2.5 py-1.5 rounded text-xs border border-current/15 hover:bg-white/5"
              >
                <ShieldCheck
                  className={`w-3.5 h-3.5 ${bitPerfect.isBitPerfect ? 'text-emerald-400' : 'text-amber-400'}`}
                />
                <span>{bitPerfect.isBitPerfect ? 'Bit-Perfect' : 'DSP Active'}</span>
              </button>

              <label className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded text-xs font-medium cursor-pointer text-white"
                style={{ backgroundColor: skin.accentHex }}
              >
                <FolderOpen className="w-3.5 h-3.5" />
                <span>Add Audio Files</span>
                <input
                  type="file"
                  multiple
                  accept="audio/*,.flac,.wav,.mp3,.ogg,.opus,.m4a,.aac,.webm"
                  className="hidden"
                  onChange={(e) => void handleFilesSelected(e.target.files)}
                />
              </label>
            </div>
          </div>

          <SpectrumVisualizer
            engine={engine}
            mode={skin.spectrumMode}
            isPlaying={isPlaying}
            accentHex={skin.accentHex}
            mutedHex={skin.mutedTextHex}
          />

          {/* Scrubber + Transport */}
          <div className="space-y-2">
            <div className="flex items-center gap-3 text-xs font-mono">
              <span className="w-10 text-right">{formatTime(positionMs)}</span>
              <input
                type="range"
                min={0}
                max={Math.max(1000, currentTrack.durationMs)}
                step={100}
                value={Math.min(positionMs, currentTrack.durationMs)}
                onChange={(e) => {
                  const nextMs = Number.parseInt(e.target.value, 10);
                  setPositionMs(nextMs);
                  engine.seek(nextMs / 1000, currentTrack, dsp);
                }}
                className="flex-1 cursor-pointer"
                style={{ accentColor: skin.accentHex }}
                aria-label="Playback position"
              />
              <span className="w-10">{formatTime(currentTrack.durationMs)}</span>
            </div>

            <div className="flex flex-wrap items-center justify-between gap-3">
              <div className="flex items-center gap-2">
                <button
                  type="button"
                  onClick={() => setShuffle((v) => !v)}
                  className="p-2 rounded border border-current/15 hover:bg-white/5"
                  style={shuffle ? { borderColor: skin.accentHex, color: skin.accentHex } : undefined}
                  aria-label="Toggle shuffle"
                >
                  <Shuffle className="w-4 h-4" />
                </button>
                <button
                  type="button"
                  onClick={() => void selectAndPlayTrack((currentIndex - 1 + tracks.length) % tracks.length, isPlaying)}
                  className="p-2 rounded border border-current/15 hover:bg-white/5"
                  aria-label="Previous track"
                >
                  <SkipBack className="w-4 h-4" />
                </button>
                <button
                  type="button"
                  onClick={() => void togglePlay()}
                  className="inline-flex items-center gap-2 px-5 py-2 rounded font-semibold text-white transition"
                  style={{ backgroundColor: skin.accentHex }}
                >
                  {isPlaying ? <Pause className="w-4 h-4" /> : <Play className="w-4 h-4" />}
                  <span>{isPlaying ? 'Pause' : 'Play'}</span>
                </button>
                <button
                  type="button"
                  onClick={() => void selectAndPlayTrack((currentIndex + 1) % tracks.length, isPlaying)}
                  className="p-2 rounded border border-current/15 hover:bg-white/5"
                  aria-label="Next track"
                >
                  <SkipForward className="w-4 h-4" />
                </button>
                <button
                  type="button"
                  onClick={() => setRepeat((v) => !v)}
                  className="p-2 rounded border border-current/15 hover:bg-white/5"
                  style={repeat ? { borderColor: skin.accentHex, color: skin.accentHex } : undefined}
                  aria-label="Toggle repeat"
                >
                  <Repeat className="w-4 h-4" />
                </button>
                <button
                  type="button"
                  onClick={() => toggleLove(currentTrack.id)}
                  className="p-2 rounded border border-current/15 hover:bg-white/5"
                  aria-label="Favorite track"
                >
                  <Heart
                    className="w-4 h-4"
                    fill={currentTrack.loved ? '#f43f5e' : 'none'}
                    color={currentTrack.loved ? '#f43f5e' : 'currentColor'}
                  />
                </button>
              </div>

              <div className="flex items-center gap-3 text-xs">
                <div className="flex items-center gap-2">
                  <Volume2 className="w-4 h-4" style={{ color: skin.mutedTextHex }} />
                  <input
                    type="range"
                    min={0}
                    max={1}
                    step={0.01}
                    value={dsp.volume}
                    onChange={(e) => setDsp({ ...dsp, volume: Number.parseFloat(e.target.value) })}
                    className="w-24"
                    style={{ accentColor: skin.accentHex }}
                    aria-label="Master volume"
                  />
                  <span className="font-mono w-9">{Math.round(dsp.volume * 100)}%</span>
                </div>
              </div>
            </div>
          </div>
        </section>

        {/* Active Tab View */}
        {activeTab === 'library' && (
          <section className="border p-4 space-y-3" style={panelStyle}>
            <div className="flex flex-wrap items-center justify-between gap-2">
              <h2 className="text-sm font-semibold">Offline Audio Library ({tracks.length} tracks)</h2>
              <span className="text-xs" style={{ color: skin.mutedTextHex }}>
                Drop local FLAC, WAV, MP3, OGG, Opus, or M4A files anywhere to play through Phazor-NG DSP
              </span>
            </div>
            <div className="divide-y divide-current/10">
              {tracks.map((tr, idx) => {
                const active = idx === currentIndex;
                const badge = classifyTrackQuality(tr);
                return (
                  <div
                    key={tr.id}
                    onClick={() => void selectAndPlayTrack(idx, true)}
                    className="py-2.5 px-2.5 flex items-center justify-between gap-3 cursor-pointer rounded transition hover:bg-white/5"
                    style={{
                      backgroundColor: active ? `${skin.accentHex}18` : undefined,
                    }}
                  >
                    <div className="flex items-center gap-3 min-w-0">
                      <span
                        className="w-6 text-xs font-mono text-right shrink-0"
                        style={{ color: active ? skin.accentHex : skin.mutedTextHex }}
                      >
                        {active && isPlaying ? '▶' : String(idx + 1).padStart(2, '0')}
                      </span>
                      <div className="min-w-0">
                        <div className="text-sm font-medium truncate" style={{ color: active ? skin.accentHex : undefined }}>
                          {tr.title}
                        </div>
                        <div className="text-xs truncate" style={{ color: skin.mutedTextHex }}>
                          {tr.artist} · {tr.album}
                        </div>
                      </div>
                    </div>

                    <div className="flex items-center gap-3 shrink-0">
                      {skin.showQualityBadges && (
                        <span className="hidden sm:inline-block text-[10px] font-mono px-2 py-0.5 rounded bg-black/25">
                          {badge.label}
                        </span>
                      )}
                      <span className="text-xs font-mono" style={{ color: skin.mutedTextHex }}>
                        {formatTime(tr.durationMs)}
                      </span>
                    </div>
                  </div>
                );
              })}
            </div>
          </section>
        )}

        {activeTab === 'dsp' && (
          <DspRackPanel
            dsp={dsp}
            onChange={setDsp}
            currentTrack={currentTrack}
            skin={skin}
            crossfadeActive={transitionPlan.shouldCrossfade}
          />
        )}

        {activeTab === 'transitions' && (
          <TransitionsLyricsPanel
            tracks={tracks}
            currentIndex={currentIndex}
            positionMs={positionMs}
            transitionCfg={transitionCfg}
            onTransitionCfgChange={setTransitionCfg}
            onUpdateTrackLyricsOffset={updateLyricOffset}
            skin={skin}
          />
        )}

        {activeTab === 'skins' && <SkinsProbePanel skin={skin} onSelectSkin={setSkin} />}
      </main>
    </div>
  );
}

export default App;
