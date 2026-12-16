export type UiIdentityPreset =
  | 'StudioDark'
  | 'MinimalistNord'
  | 'CompactClassic'
  | 'MaterialTouch'
  | 'HighContrastOled';

export type DensityMode = 'compact' | 'comfortable' | 'touch';
export type SpectrumVisualMode = 'off' | 'bars' | 'waveform' | 'prism_orbit';
export type SurfaceMaterial = 'solid' | 'liquid_glass' | 'neo_tactile';
export type EmblemId = 'resonance_prism' | 'vinyl_disc' | 'spectrum_bars' | 'waveform_badge' | 'none';

export interface VectorPrimitive {
  kind: 'C' | 'R' | 'P';
  points: Array<[number, number]>;
  colorRole: 'accent' | 'accent_dark' | 'light' | 'ink' | 'gold';
  cornerRadius: number;
}

export interface UiSkinConfig {
  id: string;
  name: string;
  targetPlatform: string;
  basePreset: UiIdentityPreset;
  darkMode: boolean;
  accentHex: string;
  surfaceBgHex: string;
  panelBgHex: string;
  textHex: string;
  mutedTextHex: string;
  borderStyle: 'hairline' | 'elevated' | 'minimal';
  surfaceMaterial: SurfaceMaterial;
  glassBlurPx: number;
  surfaceOpacity: number;
  fontFamilyStyle: 'sans' | 'editorial' | 'mono';
  navPosition: 'top' | 'rail' | 'bottom';
  coverStyle: 'prism_frame' | 'vinyl_spin' | 'full_bleed' | 'minimal_square';
  cornerRadiusPx: number;
  fontScale: number;
  density: DensityMode;
  spectrumMode: SpectrumVisualMode;
  showQualityBadges: boolean;
  showSidebarTree: boolean;
  vectorEmblem: EmblemId;
  moduleSlots: string[];
}

export const BUILTIN_IDENTITIES: UiSkinConfig[] = [
  {
    id: 'studio_dark',
    name: 'Studio DAW Dark',
    targetPlatform: 'Universal',
    basePreset: 'StudioDark',
    darkMode: true,
    accentHex: '#3b82f6',
    surfaceBgHex: '#090d16',
    panelBgHex: '#111827',
    textHex: '#f1f5f9',
    mutedTextHex: '#94a3b8',
    borderStyle: 'hairline',
    surfaceMaterial: 'solid',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'sans',
    navPosition: 'top',
    coverStyle: 'prism_frame',
    cornerRadiusPx: 10,
    fontScale: 1.0,
    density: 'comfortable',
    spectrumMode: 'bars',
    showQualityBadges: true,
    showSidebarTree: true,
    vectorEmblem: 'resonance_prism',
    moduleSlots: ['topbar', 'library_tree', 'track_table', 'eq_rack', 'now_playing'],
  },
  {
    id: 'minimal_nord',
    name: 'Nordic Editorial',
    targetPlatform: 'Universal',
    basePreset: 'MinimalistNord',
    darkMode: true,
    accentHex: '#38bdf8',
    surfaceBgHex: '#1e2430',
    panelBgHex: '#283040',
    textHex: '#eceff4',
    mutedTextHex: '#a5b4cf',
    borderStyle: 'elevated',
    surfaceMaterial: 'solid',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'editorial',
    navPosition: 'rail',
    coverStyle: 'full_bleed',
    cornerRadiusPx: 12,
    fontScale: 1.05,
    density: 'comfortable',
    spectrumMode: 'waveform',
    showQualityBadges: true,
    showSidebarTree: true,
    vectorEmblem: 'spectrum_bars',
    moduleSlots: ['topbar', 'album_grid', 'track_table', 'lyrics_drawer'],
  },
  {
    id: 'compact_classic',
    name: 'Compact Classic (640x480 / 1280x1024)',
    targetPlatform: 'Universal',
    basePreset: 'CompactClassic',
    darkMode: false,
    accentHex: '#2563eb',
    surfaceBgHex: '#f1f5f9',
    panelBgHex: '#ffffff',
    textHex: '#0f172a',
    mutedTextHex: '#475569',
    borderStyle: 'hairline',
    surfaceMaterial: 'solid',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'mono',
    navPosition: 'top',
    coverStyle: 'minimal_square',
    cornerRadiusPx: 4,
    fontScale: 0.92,
    density: 'compact',
    spectrumMode: 'off',
    showQualityBadges: true,
    showSidebarTree: true,
    vectorEmblem: 'waveform_badge',
    moduleSlots: ['menubar', 'folder_tree', 'dense_playlist', 'mini_eq'],
  },
  {
    id: 'material_touch',
    name: 'Material Touch Unified',
    targetPlatform: 'Universal',
    basePreset: 'MaterialTouch',
    darkMode: true,
    accentHex: '#60a5fa',
    surfaceBgHex: '#0f172a',
    panelBgHex: '#1e293b',
    textHex: '#f8fafc',
    mutedTextHex: '#94a3b8',
    borderStyle: 'elevated',
    surfaceMaterial: 'solid',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'sans',
    navPosition: 'bottom',
    coverStyle: 'prism_frame',
    cornerRadiusPx: 16,
    fontScale: 1.06,
    density: 'touch',
    spectrumMode: 'prism_orbit',
    showQualityBadges: true,
    showSidebarTree: false,
    vectorEmblem: 'resonance_prism',
    moduleSlots: ['cover_hero', 'swipe_queue', 'bottom_transport', 'quick_eq'],
  },
  {
    id: 'oled_zero',
    name: 'Pure OLED High-Contrast',
    targetPlatform: 'Universal',
    basePreset: 'HighContrastOled',
    darkMode: true,
    accentHex: '#10b981',
    surfaceBgHex: '#000000',
    panelBgHex: '#0a0a0a',
    textHex: '#ffffff',
    mutedTextHex: '#a1a1aa',
    borderStyle: 'minimal',
    surfaceMaterial: 'solid',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'sans',
    navPosition: 'bottom',
    coverStyle: 'vinyl_spin',
    cornerRadiusPx: 8,
    fontScale: 1.0,
    density: 'touch',
    spectrumMode: 'bars',
    showQualityBadges: true,
    showSidebarTree: false,
    vectorEmblem: 'vinyl_disc',
    moduleSlots: ['cover_hero', 'track_table', 'bottom_transport'],
  },
  {
    id: 'liquid_glass',
    name: 'Liquid Glass Translucent',
    targetPlatform: 'Universal',
    basePreset: 'MaterialTouch',
    darkMode: true,
    accentHex: '#38bdf8',
    surfaceBgHex: '#071122',
    panelBgHex: '#0f1e36',
    textHex: '#f8fafc',
    mutedTextHex: '#bae6fd',
    borderStyle: 'elevated',
    surfaceMaterial: 'liquid_glass',
    glassBlurPx: 18,
    surfaceOpacity: 0.72,
    fontFamilyStyle: 'sans',
    navPosition: 'top',
    coverStyle: 'prism_frame',
    cornerRadiusPx: 18,
    fontScale: 1.02,
    density: 'comfortable',
    spectrumMode: 'prism_orbit',
    showQualityBadges: true,
    showSidebarTree: true,
    vectorEmblem: 'resonance_prism',
    moduleSlots: ['glass_header', 'floating_deck', 'lyrics_drawer', 'eq_rack'],
  },
  {
    id: 'neo_tactile',
    name: 'Neo Tactile Soft',
    targetPlatform: 'Universal',
    basePreset: 'MinimalistNord',
    darkMode: true,
    accentHex: '#f59e0b',
    surfaceBgHex: '#161922',
    panelBgHex: '#1d212c',
    textHex: '#f1f5f9',
    mutedTextHex: '#94a3b8',
    borderStyle: 'elevated',
    surfaceMaterial: 'neo_tactile',
    glassBlurPx: 0,
    surfaceOpacity: 1.0,
    fontFamilyStyle: 'editorial',
    navPosition: 'rail',
    coverStyle: 'vinyl_spin',
    cornerRadiusPx: 16,
    fontScale: 1.02,
    density: 'comfortable',
    spectrumMode: 'waveform',
    showQualityBadges: true,
    showSidebarTree: true,
    vectorEmblem: 'vinyl_disc',
    moduleSlots: ['topbar', 'neo_deck', 'eq_rack', 'now_playing'],
  },
];

export function presetById(id: string): UiSkinConfig {
  return BUILTIN_IDENTITIES.find((s) => s.id === id) ?? BUILTIN_IDENTITIES[0];
}

export function combineSkins(
  layoutSource: UiSkinConfig,
  paletteSource: UiSkinConfig,
  typographySource: UiSkinConfig,
  customName: string,
  emblemOverride?: EmblemId
): UiSkinConfig {
  return {
    ...layoutSource,
    id: 'custom_mix',
    name: customName.trim() || `${layoutSource.name} x ${paletteSource.name}`,
    darkMode: paletteSource.darkMode,
    accentHex: paletteSource.accentHex,
    surfaceBgHex: paletteSource.surfaceBgHex,
    panelBgHex: paletteSource.panelBgHex,
    textHex: paletteSource.textHex,
    mutedTextHex: paletteSource.mutedTextHex,
    fontFamilyStyle: typographySource.fontFamilyStyle,
    fontScale: typographySource.fontScale,
    density: typographySource.density,
    cornerRadiusPx: typographySource.cornerRadiusPx,
    vectorEmblem: emblemOverride ?? layoutSource.vectorEmblem,
  };
}

export function emblemPrimitives(emblemId: EmblemId): VectorPrimitive[] {
  if (emblemId === 'none') return [];
  if (emblemId === 'resonance_prism') {
    return [
      { kind: 'P', points: [[50, 6], [92, 38], [74, 92], [16, 66]], colorRole: 'accent_dark', cornerRadius: 0 },
      { kind: 'P', points: [[50, 14], [82, 42], [46, 84], [22, 52]], colorRole: 'accent', cornerRadius: 0 },
      { kind: 'P', points: [[48, 22], [66, 46], [46, 70]], colorRole: 'light', cornerRadius: 0 },
      { kind: 'C', points: [[64, 58], [11, 11]], colorRole: 'ink', cornerRadius: 0 },
      { kind: 'C', points: [[64, 58], [5, 5]], colorRole: 'gold', cornerRadius: 0 },
    ];
  }
  if (emblemId === 'vinyl_disc') {
    return [
      { kind: 'C', points: [[50, 50], [42, 42]], colorRole: 'ink', cornerRadius: 0 },
      { kind: 'C', points: [[50, 50], [28, 28]], colorRole: 'accent_dark', cornerRadius: 0 },
      { kind: 'C', points: [[50, 50], [16, 16]], colorRole: 'accent', cornerRadius: 0 },
      { kind: 'C', points: [[50, 50], [5, 5]], colorRole: 'light', cornerRadius: 0 },
    ];
  }
  if (emblemId === 'spectrum_bars') {
    return [
      { kind: 'R', points: [[10, 12], [80, 76]], colorRole: 'accent_dark', cornerRadius: 14 },
      { kind: 'R', points: [[20, 52], [10, 24]], colorRole: 'accent', cornerRadius: 3 },
      { kind: 'R', points: [[35, 34], [10, 42]], colorRole: 'light', cornerRadius: 3 },
      { kind: 'R', points: [[50, 24], [10, 52]], colorRole: 'accent', cornerRadius: 3 },
      { kind: 'R', points: [[65, 42], [10, 34]], colorRole: 'gold', cornerRadius: 3 },
    ];
  }
  return [
    { kind: 'R', points: [[10, 10], [80, 80]], colorRole: 'accent_dark', cornerRadius: 18 },
    { kind: 'R', points: [[22, 42], [8, 16]], colorRole: 'light', cornerRadius: 4 },
    { kind: 'R', points: [[34, 28], [8, 44]], colorRole: 'accent', cornerRadius: 4 },
    { kind: 'R', points: [[46, 20], [8, 60]], colorRole: 'light', cornerRadius: 4 },
    { kind: 'R', points: [[58, 32], [8, 36]], colorRole: 'accent', cornerRadius: 4 },
    { kind: 'R', points: [[70, 40], [8, 20]], colorRole: 'gold', cornerRadius: 4 },
  ];
}

export function serializeKskin(skin: UiSkinConfig): string {
  return [
    `id=${skin.id}`,
    `name=${skin.name}`,
    `platform=${skin.targetPlatform}`,
    `dark_mode=${skin.darkMode ? '1' : '0'}`,
    `accent=${skin.accentHex}`,
    `surface_bg=${skin.surfaceBgHex}`,
    `panel_bg=${skin.panelBgHex}`,
    `text=${skin.textHex}`,
    `muted_text=${skin.mutedTextHex}`,
    `border_style=${skin.borderStyle}`,
    `surface_material=${skin.surfaceMaterial}`,
    `glass_blur_px=${skin.glassBlurPx}`,
    `surface_opacity=${skin.surfaceOpacity}`,
    `font_style=${skin.fontFamilyStyle}`,
    `nav_pos=${skin.navPosition}`,
    `cover_style=${skin.coverStyle}`,
    `radius=${skin.cornerRadiusPx}`,
    `font_scale=${skin.fontScale}`,
    `density=${skin.density}`,
    `spectrum=${skin.spectrumMode}`,
    `quality_badges=${skin.showQualityBadges ? '1' : '0'}`,
    `sidebar_tree=${skin.showSidebarTree ? '1' : '0'}`,
    `emblem=${skin.vectorEmblem}`,
    `slots=${skin.moduleSlots.join(',')}`,
  ].join('\n');
}

export function deserializeKskin(text: string): UiSkinConfig {
  const skin: UiSkinConfig = { ...presetById('studio_dark') };
  for (const rawLine of text.split(/\r?\n/)) {
    const eq = rawLine.indexOf('=');
    if (eq === -1) continue;
    const k = rawLine.slice(0, eq).trim();
    const v = rawLine.slice(eq + 1).trim();
    if (k === 'id') skin.id = v;
    else if (k === 'name') skin.name = v;
    else if (k === 'platform') skin.targetPlatform = v;
    else if (k === 'dark_mode') skin.darkMode = v === '1' || v === 'true';
    else if (k === 'accent') skin.accentHex = v;
    else if (k === 'surface_bg') skin.surfaceBgHex = v;
    else if (k === 'panel_bg') skin.panelBgHex = v;
    else if (k === 'text') skin.textHex = v;
    else if (k === 'muted_text') skin.mutedTextHex = v;
    else if (k === 'border_style' && (v === 'hairline' || v === 'elevated' || v === 'minimal')) skin.borderStyle = v;
    else if (k === 'surface_material' && (v === 'solid' || v === 'liquid_glass' || v === 'neo_tactile')) skin.surfaceMaterial = v;
    else if (k === 'glass_blur_px') {
      const n = Number.parseInt(v, 10);
      if (!Number.isNaN(n)) skin.glassBlurPx = Math.max(0, Math.min(28, n));
    } else if (k === 'surface_opacity') {
      const f = Number.parseFloat(v);
      if (!Number.isNaN(f)) skin.surfaceOpacity = Math.max(0.5, Math.min(1.0, f));
    } else if (k === 'font_style' && (v === 'sans' || v === 'editorial' || v === 'mono')) skin.fontFamilyStyle = v;
    else if (k === 'nav_pos' && (v === 'top' || v === 'rail' || v === 'bottom')) skin.navPosition = v;
    else if (k === 'cover_style' && (v === 'prism_frame' || v === 'vinyl_spin' || v === 'full_bleed' || v === 'minimal_square')) skin.coverStyle = v;
    else if (k === 'radius') {
      const n = Number.parseInt(v, 10);
      if (!Number.isNaN(n)) skin.cornerRadiusPx = Math.max(0, Math.min(28, n));
    } else if (k === 'font_scale') {
      const f = Number.parseFloat(v);
      if (!Number.isNaN(f)) skin.fontScale = Math.max(0.75, Math.min(1.5, f));
    } else if (k === 'density' && (v === 'compact' || v === 'comfortable' || v === 'touch')) skin.density = v;
    else if (k === 'spectrum' && (v === 'off' || v === 'bars' || v === 'waveform' || v === 'prism_orbit')) skin.spectrumMode = v;
    else if (k === 'quality_badges') skin.showQualityBadges = v === '1' || v === 'true';
    else if (k === 'sidebar_tree') skin.showSidebarTree = v === '1' || v === 'true';
    else if (k === 'emblem' && (v === 'resonance_prism' || v === 'vinyl_disc' || v === 'spectrum_bars' || v === 'waveform_badge' || v === 'none')) skin.vectorEmblem = v;
    else if (k === 'slots') skin.moduleSlots = v.split(',').map((s) => s.trim()).filter(Boolean);
  }
  return skin;
}
