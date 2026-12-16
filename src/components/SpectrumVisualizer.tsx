import React, { useEffect, useRef } from 'react';
import type { PhazorWebEngine } from '../audio/phazorWebEngine';
import type { SpectrumVisualMode } from '../core/uiIdentity';

interface SpectrumVisualizerProps {
  engine: PhazorWebEngine;
  mode: SpectrumVisualMode;
  isPlaying: boolean;
  accentHex: string;
  mutedHex: string;
}

export const SpectrumVisualizer: React.FC<SpectrumVisualizerProps> = ({
  engine,
  mode,
  isPlaying,
  accentHex,
  mutedHex,
}) => {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);

  useEffect(() => {
    if (mode === 'off') return;
    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const freqData = new Uint8Array(new ArrayBuffer(128));
    const timeData = new Uint8Array(new ArrayBuffer(128));
    let rafId = 0;
    let phase = 0;

    const draw = () => {
      const w = canvas.width;
      const h = canvas.height;
      ctx.clearRect(0, 0, w, h);

      const hasFreq = isPlaying && engine.getFrequencyData(freqData);
      const hasTime = isPlaying && engine.getTimeDomainData(timeData);

      if (mode === 'bars') {
        const bars = 40;
        const gap = 3;
        const barW = (w - gap * (bars - 1)) / bars;
        for (let i = 0; i < bars; i++) {
          const val = hasFreq
            ? freqData[Math.min(freqData.length - 1, Math.floor((i / bars) * 96))] / 255
            : isPlaying
              ? 0.15 + 0.1 * Math.sin(phase + i * 0.4)
              : 0.04;
          const barH = Math.max(3, val * (h - 8));
          ctx.fillStyle = val > 0.72 ? '#fbbf24' : accentHex;
          ctx.globalAlpha = 0.35 + val * 0.65;
          ctx.beginPath();
          ctx.roundRect(i * (barW + gap), h - barH - 2, barW, barH, 2);
          ctx.fill();
        }
        ctx.globalAlpha = 1;
      } else if (mode === 'waveform') {
        ctx.strokeStyle = accentHex;
        ctx.lineWidth = 2;
        ctx.beginPath();
        const slices = 96;
        for (let i = 0; i < slices; i++) {
          const x = (i / (slices - 1)) * w;
          const sample = hasTime
            ? (timeData[Math.floor((i / slices) * timeData.length)] - 128) / 128
            : isPlaying
              ? 0.12 * Math.sin(phase * 2 + i * 0.3)
              : 0;
          const y = h / 2 + sample * (h * 0.42);
          if (i === 0) ctx.moveTo(x, y);
          else ctx.lineTo(x, y);
        }
        ctx.stroke();
      } else if (mode === 'prism_orbit') {
        const cx = w / 2;
        const cy = h / 2;
        const baseR = Math.min(w, h) * 0.28;
        const pts = 48;
        ctx.strokeStyle = accentHex;
        ctx.lineWidth = 2;
        ctx.beginPath();
        for (let i = 0; i <= pts; i++) {
          const idx = i % pts;
          const angle = (idx / pts) * Math.PI * 2 + phase * 0.4;
          const amp = hasFreq ? (freqData[idx % 64] / 255) * (baseR * 0.7) : isPlaying ? 4 : 1;
          const r = baseR + amp;
          const x = cx + Math.cos(angle) * r;
          const y = cy + Math.sin(angle) * r;
          if (i === 0) ctx.moveTo(x, y);
          else ctx.lineTo(x, y);
        }
        ctx.closePath();
        ctx.stroke();

        ctx.strokeStyle = mutedHex;
        ctx.globalAlpha = 0.35;
        ctx.beginPath();
        ctx.arc(cx, cy, baseR * 0.72, 0, Math.PI * 2);
        ctx.stroke();
        ctx.globalAlpha = 1;
      }

      phase += 0.05;
      rafId = requestAnimationFrame(draw);
    };

    rafId = requestAnimationFrame(draw);
    return () => cancelAnimationFrame(rafId);
  }, [engine, mode, isPlaying, accentHex, mutedHex]);

  if (mode === 'off') {
    return (
      <div className="h-20 flex items-center justify-center text-xs opacity-60 border border-dashed border-current/20 rounded-lg">
        Spectrum visualizer disabled by current .kskin
      </div>
    );
  }

  return (
    <canvas
      ref={canvasRef}
      width={640}
      height={88}
      className="w-full h-22 rounded-lg bg-black/20"
    />
  );
};
