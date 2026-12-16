export type AudioCodecFamily =
  | 'Unknown'
  | 'Mp3'
  | 'Flac'
  | 'Alac'
  | 'Vorbis'
  | 'Opus'
  | 'Aac'
  | 'Ac3'
  | 'Eac3'
  | 'Ac4'
  | 'Dts'
  | 'TrueHd'
  | 'Wav'
  | 'Aiff'
  | 'Caf'
  | 'Wma'
  | 'Ape'
  | 'WavPack'
  | 'Tta'
  | 'Tak'
  | 'Musepack'
  | 'Speex'
  | 'Atrac'
  | 'Dsd'
  | 'TrackerModule'
  | 'GameMusicEmu'
  | 'MatroskaContainer'
  | 'MpegTsContainer'
  | 'VideoContainer';

export type AudioQualityTier =
  | 'Unknown'
  | 'Lossy'
  | 'CdQuality'
  | 'HiRes'
  | 'DsdMaster'
  | 'Surround'
  | 'DolbyAtmos'
  | 'TrackerChiptune';

export interface AudioQualityBadge {
  tier: AudioQualityTier;
  label: string;
  techDetail: string;
}

export interface KoralTrack {
  id: string;
  title: string;
  artist: string;
  album: string;
  genre: string;
  date: string;
  trackNumber: number;
  discNumber: number;
  durationMs: number;
  sampleRate: number;
  bitDepth: number;
  channels: number;
  bitrateKbps: number;
  codec: AudioCodecFamily;
  extension: string;
  fileSizeBytes: number;
  rgTrackGain: number;
  rgTrackPeak: number;
  rgAlbumGain: number;
  rgAlbumPeak: number;
  integratedLufs: number;
  leadingSilenceMs: number;
  trailingSilenceMs: number;
  lowEnergyTailMs: number;
  abruptEnding: boolean;
  progressiveIntro: boolean;
  hasReverbTail: boolean;
  hasVocalsAtStart: boolean;
  hasVocalsAtEnd: boolean;
  isSpokenWord: boolean;
  precomputedBpm: number;
  loved: boolean;
  lyricsRaw: string;
  lyricOffsetMs: number;
  /** Real File object URL when user drops or picks local audio, or synth preset key */
  objectUrl?: string;
  synthPreset?: 'fragments' | 'subbass' | 'harmonics' | 'ambient';
}

export const DEMO_TRACKS: KoralTrack[] = [
  {
    id: 'demo-1',
    title: 'Fragments of Time (24-bit Master)',
    artist: 'Daft Punk · Todd Edwards',
    album: 'Random Access Memories',
    genre: 'Electronic / Nu-Disco',
    date: '2013',
    trackNumber: 12,
    discNumber: 1,
    durationMs: 42000,
    sampleRate: 88200,
    bitDepth: 24,
    channels: 2,
    bitrateKbps: 2816,
    codec: 'Flac',
    extension: '.flac',
    fileSizeBytes: 14784000,
    rgTrackGain: -3.2,
    rgTrackPeak: 0.95,
    rgAlbumGain: -3.4,
    rgAlbumPeak: 0.98,
    integratedLufs: -14.8,
    leadingSilenceMs: 120,
    trailingSilenceMs: 380,
    lowEnergyTailMs: 2600,
    abruptEnding: false,
    progressiveIntro: true,
    hasReverbTail: true,
    hasVocalsAtStart: false,
    hasVocalsAtEnd: false,
    isSpokenWord: false,
    precomputedBpm: 113,
    loved: true,
    lyricOffsetMs: 0,
    synthPreset: 'fragments',
    lyricsRaw: `[ti:Fragments of Time (24-bit Master)]
[ar:Daft Punk · Todd Edwards]
[al:Random Access Memories]
[00:00.00]<00:00.00>Driving <00:01.20>this <00:02.00>road <00:03.20>down <00:04.20>to <00:05.00>Paradise
[00:06.50]<00:06.50>Letting <00:07.80>the <00:08.60>light <00:09.90>hit <00:11.00>the <00:11.80>morning <00:13.00>sky
[00:14.50]<00:14.50>Familiar <00:16.20>warmth <00:17.50>inside <00:19.00>the <00:20.00>analog <00:21.40>hum
[00:23.00]<00:23.00>Every <00:24.50>transient <00:26.20>clear <00:27.80>and <00:29.00>aligned
[00:31.00]<00:31.00>Keeping <00:32.60>these <00:34.00>fragments <00:36.20>of <00:37.50>time`,
  },
  {
    id: 'demo-2',
    title: 'Horizon (16-bit Red Book Reference)',
    artist: 'Daft Punk',
    album: 'Random Access Memories',
    genre: 'Ambient Electronic',
    date: '2013',
    trackNumber: 13,
    discNumber: 1,
    durationMs: 36000,
    sampleRate: 44100,
    bitDepth: 16,
    channels: 2,
    bitrateKbps: 1411,
    codec: 'Wav',
    extension: '.wav',
    fileSizeBytes: 6350400,
    rgTrackGain: -1.1,
    rgTrackPeak: 0.89,
    rgAlbumGain: -3.4,
    rgAlbumPeak: 0.98,
    integratedLufs: -16.9,
    leadingSilenceMs: 0,
    trailingSilenceMs: 650,
    lowEnergyTailMs: 4200,
    abruptEnding: false,
    progressiveIntro: true,
    hasReverbTail: true,
    hasVocalsAtStart: false,
    hasVocalsAtEnd: false,
    isSpokenWord: false,
    precomputedBpm: 88,
    loved: false,
    lyricOffsetMs: 0,
    synthPreset: 'ambient',
    lyricsRaw: `[ti:Horizon]
[ar:Daft Punk]
[00:00.00]Instrumental acoustic pedal steel & synth swell
[00:08.00]Sequential album track — gapless continuity preserved
[00:18.00]Wide stereo image · BS2B binaural crossfeed recommended`,
  },
  {
    id: 'demo-3',
    title: 'Neon Resonance (Sub-Bass & Transient Study)',
    artist: 'Koral Lab DSP',
    album: 'Phazor-NG Calibration',
    genre: 'Electronic / Reference',
    date: '2025',
    trackNumber: 1,
    discNumber: 1,
    durationMs: 32000,
    sampleRate: 96000,
    bitDepth: 24,
    channels: 2,
    bitrateKbps: 3120,
    codec: 'Flac',
    extension: '.flac',
    fileSizeBytes: 12480000,
    rgTrackGain: -5.4,
    rgTrackPeak: 0.99,
    rgAlbumGain: -5.4,
    rgAlbumPeak: 0.99,
    integratedLufs: -12.6,
    leadingSilenceMs: 40,
    trailingSilenceMs: 110,
    lowEnergyTailMs: 900,
    abruptEnding: true,
    progressiveIntro: false,
    hasReverbTail: false,
    hasVocalsAtStart: false,
    hasVocalsAtEnd: false,
    isSpokenWord: false,
    precomputedBpm: 124,
    loved: true,
    lyricOffsetMs: 0,
    synthPreset: 'subbass',
    lyricsRaw: `[ti:Neon Resonance]
[ar:Koral Lab DSP]
[00:00.00]31-Band ISO Parametric EQ test signal active
[00:08.00]Sub-bass fundamental at 55 Hz + harmonic overtones
[00:16.00]Auto-headroom prevents digital clipping during +12 dB boosts
[00:24.00]ReplayGain 2.0 (-18 LUFS) normalizes perceived loudness`,
  },
  {
    id: 'demo-4',
    title: '夜明けのメロディ (Yoake no Melody)',
    artist: 'Aoi Ensemble',
    album: 'Glass & Tape',
    genre: 'Chamber Electronic',
    date: '2024',
    trackNumber: 4,
    discNumber: 1,
    durationMs: 38000,
    sampleRate: 48000,
    bitDepth: 24,
    channels: 2,
    bitrateKbps: 1840,
    codec: 'Alac',
    extension: '.m4a',
    fileSizeBytes: 8740000,
    rgTrackGain: -2.0,
    rgTrackPeak: 0.91,
    rgAlbumGain: -2.2,
    rgAlbumPeak: 0.94,
    integratedLufs: -15.8,
    leadingSilenceMs: 90,
    trailingSilenceMs: 450,
    lowEnergyTailMs: 3100,
    abruptEnding: false,
    progressiveIntro: true,
    hasReverbTail: true,
    hasVocalsAtStart: true,
    hasVocalsAtEnd: false,
    isSpokenWord: false,
    precomputedBpm: 96,
    loved: false,
    lyricOffsetMs: 0,
    synthPreset: 'harmonics',
    lyricsRaw: `[ti:夜明けのメロディ]
[ar:Aoi Ensemble]
[00:00.00]{0,1800}よあけの {1800,1900}ひかりが {3700,2300}しずかに
[00:07.00]{7000,2000}おとの {9000,2400}なみを {11400,2600}つむいでいく
[00:15.00]{15000,2200}こころの {17200,2400}おくに {19600,2800}ひびく
[00:24.00]{24000,2600}あたらしい {26600,3200}あさのおと`,
  },
];
