import type { AudioCodecFamily, AudioQualityBadge, KoralTrack } from './types';

export interface CodecCapability {
  id: string;
  displayName: string;
  family: AudioCodecFamily;
  defaultContainer: string;
  lossless: boolean;
  supportsMultichannel: boolean;
  supportsGapless: boolean;
  maxChannels: number;
  webPlayable: boolean;
}

export interface MediaProbeResult {
  containerName: string;
  codec: AudioCodecFamily;
  codecName: string;
  lossless: boolean;
  multichannelCapable: boolean;
  recommendedBackend: string;
}

export const CODEC_CAPABILITIES: CodecCapability[] = [
  { id: 'mp3', displayName: 'MPEG-1/2 Layer III (MP3)', family: 'Mp3', defaultContainer: 'ID3 / MPEG', lossless: false, supportsMultichannel: false, supportsGapless: true, maxChannels: 2, webPlayable: true },
  { id: 'aac', displayName: 'AAC-LC / HE-AAC / xHE-AAC', family: 'Aac', defaultContainer: 'MP4 / ISO-BMFF', lossless: false, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'alac', displayName: 'Apple Lossless (ALAC)', family: 'Alac', defaultContainer: 'MP4 / ISO-BMFF', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: false },
  { id: 'flac', displayName: 'Free Lossless Audio Codec (FLAC)', family: 'Flac', defaultContainer: 'FLAC Stream', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'opus', displayName: 'Opus (Stereo & 5.1/7.1)', family: 'Opus', defaultContainer: 'Ogg / WebM', lossless: false, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'vorbis', displayName: 'Ogg Vorbis', family: 'Vorbis', defaultContainer: 'Ogg', lossless: false, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'wav', displayName: 'Linear PCM / RF64 / BWF', family: 'Wav', defaultContainer: 'RIFF WAVE', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'aiff', displayName: 'AIFF / AIFF-C', family: 'Aiff', defaultContainer: 'AIFF', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: false },
  { id: 'dsd', displayName: 'DSD (DSF / DFF / SACD)', family: 'Dsd', defaultContainer: 'DSF / DSDIFF', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 6, webPlayable: false },
  { id: 'ac3', displayName: 'Dolby Digital (AC-3)', family: 'Ac3', defaultContainer: 'Raw Bitstream', lossless: false, supportsMultichannel: true, supportsGapless: false, maxChannels: 6, webPlayable: false },
  { id: 'eac3', displayName: 'Dolby Digital Plus (E-AC-3)', family: 'Eac3', defaultContainer: 'Raw Bitstream', lossless: false, supportsMultichannel: true, supportsGapless: false, maxChannels: 8, webPlayable: false },
  { id: 'ac4', displayName: 'Dolby AC-4', family: 'Ac4', defaultContainer: 'Raw Bitstream', lossless: false, supportsMultichannel: true, supportsGapless: false, maxChannels: 8, webPlayable: false },
  { id: 'dts', displayName: 'DTS / DTS-HD Master Audio', family: 'Dts', defaultContainer: 'Raw Bitstream', lossless: false, supportsMultichannel: true, supportsGapless: false, maxChannels: 8, webPlayable: false },
  { id: 'truehd', displayName: 'Dolby TrueHD / MLP', family: 'TrueHd', defaultContainer: 'Matroska', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: false },
  { id: 'ape', displayName: "Monkey's Audio (APE)", family: 'Ape', defaultContainer: 'Raw Bitstream', lossless: true, supportsMultichannel: false, supportsGapless: true, maxChannels: 2, webPlayable: false },
  { id: 'wavpack', displayName: 'WavPack (.wv)', family: 'WavPack', defaultContainer: 'Raw Bitstream', lossless: true, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: false },
  { id: 'mka', displayName: 'Matroska / WebM Audio', family: 'MatroskaContainer', defaultContainer: 'Matroska / WebM', lossless: false, supportsMultichannel: true, supportsGapless: true, maxChannels: 8, webPlayable: true },
  { id: 'tracker', displayName: 'Tracker Modules (MOD/XM/S3M/IT)', family: 'TrackerModule', defaultContainer: 'Tracker', lossless: false, supportsMultichannel: false, supportsGapless: true, maxChannels: 2, webPlayable: false },
  { id: 'gme', displayName: 'Retro Game Chiptunes (NSF/SPC/VGM)', family: 'GameMusicEmu', defaultContainer: 'Game Chiptune', lossless: false, supportsMultichannel: false, supportsGapless: true, maxChannels: 2, webPlayable: false },
];

export function detectCodecFromExtension(filenameOrExt: string): AudioCodecFamily {
  const dot = filenameOrExt.lastIndexOf('.');
  const ext = (dot >= 0 ? filenameOrExt.slice(dot + 1) : filenameOrExt).toLowerCase();
  switch (ext) {
    case 'mp3':
      return 'Mp3';
    case 'flac':
      return 'Flac';
    case 'alac':
      return 'Alac';
    case 'ogg':
    case 'oga':
      return 'Vorbis';
    case 'opus':
      return 'Opus';
    case 'aac':
    case 'm4a':
    case 'mp4':
      return 'Aac';
    case 'wav':
    case 'rf64':
      return 'Wav';
    case 'aif':
    case 'aiff':
      return 'Aiff';
    case 'dsf':
    case 'dff':
      return 'Dsd';
    case 'ac3':
      return 'Ac3';
    case 'eac3':
    case 'ec3':
      return 'Eac3';
    case 'dts':
      return 'Dts';
    case 'ape':
      return 'Ape';
    case 'wv':
      return 'WavPack';
    case 'mka':
    case 'webm':
      return 'MatroskaContainer';
    case 'mod':
    case 'xm':
    case 's3m':
    case 'it':
      return 'TrackerModule';
    default:
      return 'Unknown';
  }
}

function matchAscii(bytes: Uint8Array, sig: string, offset = 0): boolean {
  if (bytes.length < offset + sig.length) return false;
  for (let i = 0; i < sig.length; i++) {
    if (bytes[offset + i] !== sig.charCodeAt(i)) return false;
  }
  return true;
}

function containsAscii(bytes: Uint8Array, needle: string): boolean {
  if (bytes.length < needle.length) return false;
  outer: for (let i = 0; i <= bytes.length - needle.length; i++) {
    for (let j = 0; j < needle.length; j++) {
      if (bytes[i + j] !== needle.charCodeAt(j)) continue outer;
    }
    return true;
  }
  return false;
}

export function probeMagicHeader(bytes: Uint8Array, extHint = ''): MediaProbeResult {
  if (matchAscii(bytes, 'fLaC')) {
    return { containerName: 'FLAC Stream', codec: 'Flac', codecName: 'FLAC', lossless: true, multichannelCapable: true, recommendedBackend: 'WebAudio / BuiltinFastPath' };
  }
  if (matchAscii(bytes, 'DSD ') || matchAscii(bytes, 'FRM8')) {
    return { containerName: matchAscii(bytes, 'DSD ') ? 'DSD DSF' : 'DSD DSDIFF', codec: 'Dsd', codecName: 'DSD', lossless: true, multichannelCapable: true, recommendedBackend: 'Native BuiltinFastPath (DSD)' };
  }
  if (matchAscii(bytes, 'RIFF') || matchAscii(bytes, 'RF64')) {
    return { containerName: 'RIFF WAVE', codec: 'Wav', codecName: 'Linear PCM (WAV)', lossless: true, multichannelCapable: true, recommendedBackend: 'WebAudio / BuiltinFastPath' };
  }
  if (matchAscii(bytes, 'OggS')) {
    const isOpus = containsAscii(bytes, 'OpusHead');
    return {
      containerName: 'Ogg',
      codec: isOpus ? 'Opus' : 'Vorbis',
      codecName: isOpus ? 'Opus' : 'Ogg Vorbis',
      lossless: false,
      multichannelCapable: true,
      recommendedBackend: isOpus ? 'WebAudio / OpusMultichannel' : 'WebAudio / BuiltinFastPath',
    };
  }
  if (matchAscii(bytes, 'ID3') || (bytes.length >= 2 && bytes[0] === 0xff && (bytes[1] & 0xe0) === 0xe0)) {
    return { containerName: 'ID3 / MPEG', codec: 'Mp3', codecName: 'MP3', lossless: false, multichannelCapable: false, recommendedBackend: 'WebAudio / BuiltinFastPath' };
  }
  if (bytes.length >= 8 && matchAscii(bytes, 'ftyp', 4)) {
    const isAlac = containsAscii(bytes, 'alac');
    return {
      containerName: 'MP4 / ISO-BMFF',
      codec: isAlac ? 'Alac' : 'Aac',
      codecName: isAlac ? 'Apple Lossless (ALAC)' : 'AAC',
      lossless: isAlac,
      multichannelCapable: true,
      recommendedBackend: isAlac ? 'Native FFmpegLibav' : 'WebAudio / MediaCodec',
    };
  }
  if (bytes.length >= 4 && bytes[0] === 0x1a && bytes[1] === 0x45 && bytes[2] === 0xdf && bytes[3] === 0xa3) {
    return { containerName: 'Matroska / WebM', codec: 'MatroskaContainer', codecName: 'WebM / MKA', lossless: false, multichannelCapable: true, recommendedBackend: 'WebAudio / FFmpegLibav' };
  }
  const fallback = detectCodecFromExtension(extHint);
  const cap = CODEC_CAPABILITIES.find((c) => c.family === fallback);
  return {
    containerName: cap?.defaultContainer ?? 'Unknown',
    codec: fallback,
    codecName: cap?.displayName ?? 'Unknown',
    lossless: cap?.lossless ?? false,
    multichannelCapable: cap?.supportsMultichannel ?? false,
    recommendedBackend: cap?.webPlayable ? 'WebAudio API' : 'Native C++ / FFmpeg',
  };
}

export function classifyTrackQuality(track: KoralTrack): AudioQualityBadge {
  const srKhz = (track.sampleRate / 1000).toFixed(track.sampleRate % 1000 === 0 ? 0 : 1);
  if (track.codec === 'Dsd') {
    return { tier: 'DsdMaster', label: 'DSD MASTER', techDetail: `${srKhz} kHz · 1-bit` };
  }
  if (track.channels > 2) {
    return { tier: 'Surround', label: `${track.channels}.0 SURROUND`, techDetail: `${srKhz} kHz · ${track.bitDepth}-bit` };
  }
  const lossless = ['Flac', 'Alac', 'Wav', 'Aiff', 'Caf', 'Ape', 'WavPack', 'Tta', 'Tak', 'TrueHd'].includes(track.codec);
  if (lossless && (track.sampleRate > 48000 || track.bitDepth > 16)) {
    return { tier: 'HiRes', label: 'HI-RES LOSSLESS', techDetail: `${srKhz} kHz · ${track.bitDepth}-bit` };
  }
  if (lossless) {
    return { tier: 'CdQuality', label: 'CD LOSSLESS', techDetail: `${srKhz} kHz · ${track.bitDepth}-bit` };
  }
  return {
    tier: 'Lossy',
    label: track.codec.toUpperCase(),
    techDetail: `${track.bitrateKbps || 320} kbps · ${srKhz} kHz`,
  };
}
