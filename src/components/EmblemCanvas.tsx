import React from 'react';
import { emblemPrimitives, type EmblemId } from '../core/uiIdentity';

interface EmblemCanvasProps {
  emblemId: EmblemId;
  accentHex: string;
  size?: number;
  spinning?: boolean;
}

function darkenHex(hex: string, factor = 0.65): string {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return '#1e3a8a';
  const r = Math.round(Number.parseInt(clean.slice(0, 2), 16) * factor);
  const g = Math.round(Number.parseInt(clean.slice(2, 4), 16) * factor);
  const b = Math.round(Number.parseInt(clean.slice(4, 6), 16) * factor);
  return `rgb(${r}, ${g}, ${b})`;
}

export const EmblemCanvas: React.FC<EmblemCanvasProps> = ({
  emblemId,
  accentHex,
  size = 44,
  spinning = false,
}) => {
  const shapes = emblemPrimitives(emblemId);
  const accentDark = darkenHex(accentHex, 0.65);

  const resolveColor = (role: string) => {
    switch (role) {
      case 'accent':
        return accentHex;
      case 'accent_dark':
        return accentDark;
      case 'light':
        return '#f8fafc';
      case 'gold':
        return '#fbbf24';
      default:
        return '#0f172a';
    }
  };

  if (shapes.length === 0) {
    return null;
  }

  return (
    <svg
      width={size}
      height={size}
      viewBox="0 0 100 100"
      className={spinning ? 'animate-[spin_8s_linear_infinite]' : ''}
      aria-label={`Koral emblem ${emblemId}`}
    >
      {shapes.map((shape, idx) => {
        const fill = resolveColor(shape.colorRole);
        if (shape.kind === 'C' && shape.points.length >= 2) {
          return (
            <circle
              key={idx}
              cx={shape.points[0][0]}
              cy={shape.points[0][1]}
              r={shape.points[1][0]}
              fill={fill}
            />
          );
        }
        if (shape.kind === 'R' && shape.points.length >= 2) {
          return (
            <rect
              key={idx}
              x={shape.points[0][0]}
              y={shape.points[0][1]}
              width={shape.points[1][0]}
              height={shape.points[1][1]}
              rx={shape.cornerRadius}
              ry={shape.cornerRadius}
              fill={fill}
            />
          );
        }
        if (shape.kind === 'P' && shape.points.length >= 3) {
          const pts = shape.points.map(([x, y]) => `${x},${y}`).join(' ');
          return <polygon key={idx} points={pts} fill={fill} />;
        }
        return null;
      })}
    </svg>
  );
};
