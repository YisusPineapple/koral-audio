#include "koral/codec_registry.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace koral {

namespace {

bool contains_bytes(std::span<const uint8_t> hay, const char *needle, size_t nlen) {
  if (hay.size() < nlen || nlen == 0) return false;
  for (size_t i = 0; i + nlen <= hay.size(); ++i) {
    if (std::memcmp(hay.data() + i, needle, nlen) == 0) {
      return true;
    }
  }
  return false;
}

bool starts_with_bytes(std::span<const uint8_t> buf, const char *sig, size_t len) {
  return buf.size() >= len && std::memcmp(buf.data(), sig, len) == 0;
}

std::string normalize_ext(std::string_view ext_in) {
  size_t dot = ext_in.rfind('.');
  std::string_view tail = (dot != std::string_view::npos) ? ext_in.substr(dot + 1) : ext_in;
  std::string out(tail);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

} // namespace

const std::vector<CodecCapability> &CodecRegistry::all_codecs() {
  static const std::vector<CodecCapability> kRegistry = {
      {"mp3", "MPEG-1/2 Layer III (MP3)", AudioCodecFamily::Mp3, ContainerKind::Id3OrMpeg,
       false, false, true, 2, DecoderBackend::BuiltinFastPath, DecoderBackend::AndroidMediaCodec},
      {"aac", "AAC-LC / HE-AAC / xHE-AAC", AudioCodecFamily::Aac, ContainerKind::Mp4IsoBmff,
       false, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::AndroidMediaCodec},
      {"alac", "Apple Lossless (ALAC)", AudioCodecFamily::Alac, ContainerKind::Mp4IsoBmff,
       true, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"flac", "Free Lossless Audio Codec (FLAC)", AudioCodecFamily::Flac, ContainerKind::FlacStream,
       true, true, true, 8, DecoderBackend::BuiltinFastPath, DecoderBackend::BuiltinFastPath},
      {"opus", "Opus (Stereo & Multichannel 5.1/7.1)", AudioCodecFamily::Opus, ContainerKind::Ogg,
       false, true, true, 8, DecoderBackend::OpusMultichannel, DecoderBackend::OpusMultichannel},
      {"vorbis", "Ogg Vorbis", AudioCodecFamily::Vorbis, ContainerKind::Ogg,
       false, true, true, 8, DecoderBackend::BuiltinFastPath, DecoderBackend::FFmpegLibav},
      {"ac3", "Dolby Digital (AC-3)", AudioCodecFamily::Ac3, ContainerKind::RawBitstream,
       false, true, false, 6, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"eac3", "Dolby Digital Plus (E-AC-3)", AudioCodecFamily::Eac3, ContainerKind::RawBitstream,
       false, true, false, 8, DecoderBackend::FFmpegLibav, DecoderBackend::AndroidMediaCodec},
      {"ac4", "Dolby AC-4", AudioCodecFamily::Ac4, ContainerKind::RawBitstream,
       false, true, false, 8, DecoderBackend::FFmpegLibav, DecoderBackend::AndroidMediaCodec},
      {"dts", "DTS / DTS-HD Master Audio", AudioCodecFamily::Dts, ContainerKind::RawBitstream,
       false, true, false, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"truehd", "Dolby TrueHD / MLP", AudioCodecFamily::TrueHd, ContainerKind::MatroskaWebm,
       true, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"wav", "Linear PCM / RF64 / BWF", AudioCodecFamily::Wav, ContainerKind::RiffWave,
       true, true, true, 8, DecoderBackend::BuiltinFastPath, DecoderBackend::BuiltinFastPath},
      {"aiff", "AIFF / AIFF-C", AudioCodecFamily::Aiff, ContainerKind::Aiff,
       true, true, true, 8, DecoderBackend::BuiltinFastPath, DecoderBackend::BuiltinFastPath},
      {"caf", "Apple Core Audio (CAF)", AudioCodecFamily::Caf, ContainerKind::AppleCaf,
       true, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"ape", "Monkey's Audio (APE)", AudioCodecFamily::Ape, ContainerKind::RawBitstream,
       true, false, true, 2, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"wavpack", "WavPack (.wv)", AudioCodecFamily::WavPack, ContainerKind::RawBitstream,
       true, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"tta", "True Audio (TTA)", AudioCodecFamily::Tta, ContainerKind::RawBitstream,
       true, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"tak", "TAK / OptimFROG Lossless", AudioCodecFamily::Tak, ContainerKind::RawBitstream,
       true, true, true, 6, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"mpc", "Musepack (SV7 / SV8)", AudioCodecFamily::Musepack, ContainerKind::RawBitstream,
       false, false, true, 2, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"speex", "Speex Speech", AudioCodecFamily::Speex, ContainerKind::Ogg,
       false, false, true, 2, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"wma", "WMA / WMA Pro / WMA Lossless", AudioCodecFamily::Wma, ContainerKind::AsfWma,
       false, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"atrac", "Sony ATRAC3 / ATRAC9", AudioCodecFamily::Atrac, ContainerKind::RawBitstream,
       false, true, true, 8, DecoderBackend::FFmpegLibav, DecoderBackend::FFmpegLibav},
      {"dsd", "DSD (DSF / DFF / SACD)", AudioCodecFamily::Dsd, ContainerKind::DsdDsf,
       true, true, true, 6, DecoderBackend::BuiltinFastPath, DecoderBackend::BuiltinFastPath},
      {"mka", "Matroska / WebM Audio (MKV/MKA/WEBM)", AudioCodecFamily::MatroskaContainer,
       ContainerKind::MatroskaWebm, false, true, true, 8, DecoderBackend::FFmpegLibav,
       DecoderBackend::FFmpegLibav},
      {"mpegts", "MPEG Transport / Program Stream", AudioCodecFamily::MpegTsContainer,
       ContainerKind::MpegTs, false, true, false, 8, DecoderBackend::FFmpegLibav,
       DecoderBackend::FFmpegLibav},
      {"tracker", "Tracker Modules (MOD/XM/S3M/IT/MPTM)", AudioCodecFamily::TrackerModule,
       ContainerKind::Tracker, false, false, true, 2, DecoderBackend::LibOpenMpt,
       DecoderBackend::LibOpenMpt},
      {"gme", "Retro Game Chiptunes (NSF/SPC/VGM/PSF)", AudioCodecFamily::GameMusicEmu,
       ContainerKind::GameChiptune, false, false, true, 2, DecoderBackend::LibGme,
       DecoderBackend::LibGme},
  };
  return kRegistry;
}

bool CodecRegistry::is_supported_extension(std::string_view ext_or_filename) {
  std::string ext = normalize_ext(ext_or_filename);
  if (ext.empty()) return false;
  return detect_codec_from_extension(ext) != AudioCodecFamily::Unknown;
}

MediaProbeResult CodecRegistry::probe_magic_header(std::span<const uint8_t> b,
                                                   std::string_view ext_hint) {
  MediaProbeResult res;
  std::string ext = normalize_ext(ext_hint);

  /* 1. FLAC raw stream */
  if (starts_with_bytes(b, "fLaC", 4)) {
    res.container = ContainerKind::FlacStream;
    res.codec = AudioCodecFamily::Flac;
    res.codec_name = "FLAC";
    res.container_name = "FLAC";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::BuiltinFastPath;
    return res;
  }

  /* 2. Ogg container: inspect payload packet signature for Opus / FLAC / Vorbis / Speex */
  if (starts_with_bytes(b, "OggS", 4)) {
    res.container = ContainerKind::Ogg;
    res.container_name = "Ogg";
    res.multichannel_capable = true;
    if (contains_bytes(b, "OpusHead", 8)) {
      res.codec = AudioCodecFamily::Opus;
      res.codec_name = "Opus";
      res.recommended_backend = DecoderBackend::OpusMultichannel;
      return res;
    }
    if (contains_bytes(b, "\x7f" "FLAC", 5)) {
      res.codec = AudioCodecFamily::Flac;
      res.codec_name = "Ogg FLAC";
      res.lossless = true;
      res.recommended_backend = DecoderBackend::FFmpegLibav;
      return res;
    }
    if (contains_bytes(b, "Speex   ", 8)) {
      res.codec = AudioCodecFamily::Speex;
      res.codec_name = "Speex";
      res.multichannel_capable = false;
      res.recommended_backend = DecoderBackend::FFmpegLibav;
      return res;
    }
    res.codec = AudioCodecFamily::Vorbis;
    res.codec_name = "Vorbis";
    res.recommended_backend = DecoderBackend::BuiltinFastPath;
    return res;
  }

  /* 3. Matroska / WebM EBML header (0x1A 0x45 0xDF 0xA3) */
  if (b.size() >= 4 && b[0] == 0x1A && b[1] == 0x45 && b[2] == 0xDF && b[3] == 0xA3) {
    res.container = ContainerKind::MatroskaWebm;
    res.container_name = (ext == "webm") ? "WebM" : "Matroska (MKV/MKA)";
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    if (contains_bytes(b, "A_OPUS", 6)) {
      res.codec = AudioCodecFamily::Opus;
      res.codec_name = "Opus (Matroska)";
    } else if (contains_bytes(b, "A_AC4", 5)) {
      res.codec = AudioCodecFamily::Ac4;
      res.codec_name = "Dolby AC-4 (Matroska)";
    } else if (contains_bytes(b, "A_EAC3", 6)) {
      res.codec = AudioCodecFamily::Eac3;
      res.codec_name = "Dolby Digital Plus E-AC-3 (Matroska)";
    } else if (contains_bytes(b, "A_AC3", 5)) {
      res.codec = AudioCodecFamily::Ac3;
      res.codec_name = "Dolby Digital AC-3 (Matroska)";
    } else if (contains_bytes(b, "A_TRUEHD", 8)) {
      res.codec = AudioCodecFamily::TrueHd;
      res.codec_name = "Dolby TrueHD (Matroska)";
      res.lossless = true;
    } else if (contains_bytes(b, "A_FLAC", 6)) {
      res.codec = AudioCodecFamily::Flac;
      res.codec_name = "FLAC (Matroska)";
      res.lossless = true;
    } else if (contains_bytes(b, "A_ALAC", 6)) {
      res.codec = AudioCodecFamily::Alac;
      res.codec_name = "ALAC (Matroska)";
      res.lossless = true;
    } else if (contains_bytes(b, "A_DTS", 5)) {
      res.codec = AudioCodecFamily::Dts;
      res.codec_name = "DTS (Matroska)";
    } else {
      res.codec = AudioCodecFamily::MatroskaContainer;
      res.codec_name = "Matroska Audio";
    }
    return res;
  }

  /* 4. MP4 / M4A / ISOBMFF ('ftyp' at byte 4) */
  if (b.size() >= 12 && std::memcmp(b.data() + 4, "ftyp", 4) == 0) {
    res.container = ContainerKind::Mp4IsoBmff;
    res.container_name = "MP4 / M4A (ISOBMFF)";
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    if (contains_bytes(b, "alac", 4)) {
      res.codec = AudioCodecFamily::Alac;
      res.codec_name = "ALAC (Apple Lossless)";
      res.lossless = true;
    } else if (contains_bytes(b, "ac-4", 4)) {
      res.codec = AudioCodecFamily::Ac4;
      res.codec_name = "Dolby AC-4 (MP4)";
    } else if (contains_bytes(b, "ec-3", 4)) {
      res.codec = AudioCodecFamily::Eac3;
      res.codec_name = "Dolby Digital Plus E-AC-3 (MP4)";
    } else if (contains_bytes(b, "ac-3", 4)) {
      res.codec = AudioCodecFamily::Ac3;
      res.codec_name = "Dolby Digital AC-3 (MP4)";
    } else if (contains_bytes(b, "Opus", 4)) {
      res.codec = AudioCodecFamily::Opus;
      res.codec_name = "Opus (MP4)";
    } else if (contains_bytes(b, "fLaC", 4)) {
      res.codec = AudioCodecFamily::Flac;
      res.codec_name = "FLAC (MP4)";
      res.lossless = true;
    } else {
      res.codec = AudioCodecFamily::Aac;
      res.codec_name = "AAC / M4A";
    }
    return res;
  }

  /* 5. RIFF WAVE / RF64 */
  if (starts_with_bytes(b, "RIFF", 4) || starts_with_bytes(b, "RF64", 4)) {
    res.container = starts_with_bytes(b, "RF64", 4) ? ContainerKind::Rf64Wave : ContainerKind::RiffWave;
    res.codec = AudioCodecFamily::Wav;
    res.codec_name = "PCM / RIFF WAVE";
    res.container_name = (res.container == ContainerKind::Rf64Wave) ? "RF64" : "RIFF WAVE";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::BuiltinFastPath;
    return res;
  }

  /* 6. AIFF / Apple CAF */
  if (starts_with_bytes(b, "FORM", 4) && b.size() >= 12 &&
      (std::memcmp(b.data() + 8, "AIFF", 4) == 0 || std::memcmp(b.data() + 8, "AIFC", 4) == 0)) {
    res.container = ContainerKind::Aiff;
    res.codec = AudioCodecFamily::Aiff;
    res.codec_name = "AIFF PCM";
    res.container_name = "AIFF";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::BuiltinFastPath;
    return res;
  }
  if (starts_with_bytes(b, "caff", 4)) {
    res.container = ContainerKind::AppleCaf;
    res.container_name = "Apple CAF";
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    if (contains_bytes(b, "alac", 4)) {
      res.codec = AudioCodecFamily::Alac;
      res.codec_name = "ALAC (CAF)";
    } else {
      res.codec = AudioCodecFamily::Caf;
      res.codec_name = "CAF Lossless/PCM";
    }
    res.lossless = true;
    return res;
  }

  /* 7. DSD (DSF & DFF) */
  if (starts_with_bytes(b, "DSD ", 4) || starts_with_bytes(b, "FRM8", 4)) {
    res.container = starts_with_bytes(b, "DSD ", 4) ? ContainerKind::DsdDsf : ContainerKind::DsdDff;
    res.codec = AudioCodecFamily::Dsd;
    res.codec_name = "DSD (1-bit Direct Stream)";
    res.container_name = (res.container == ContainerKind::DsdDsf) ? "DSF" : "DFF";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::BuiltinFastPath;
    return res;
  }

  /* 8. Raw Dolby AC-4 sync word (0xAC40 or 0xAC41) */
  if (b.size() >= 2 && b[0] == 0xAC && (b[1] == 0x40 || b[1] == 0x41)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::Ac4;
    res.codec_name = "Dolby AC-4";
    res.container_name = "Raw AC-4";
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }

  /* 9. Raw Dolby AC-3 vs E-AC-3 sync word (0x0B77) */
  if (b.size() >= 6 && b[0] == 0x0B && b[1] == 0x77) {
    uint8_t bsid = static_cast<uint8_t>((b[5] >> 3) & 0x1F);
    res.container = ContainerKind::RawBitstream;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    if (bsid > 10) {
      res.codec = AudioCodecFamily::Eac3;
      res.codec_name = "Dolby Digital Plus (E-AC-3)";
      res.container_name = "Raw E-AC-3";
    } else {
      res.codec = AudioCodecFamily::Ac3;
      res.codec_name = "Dolby Digital (AC-3)";
      res.container_name = "Raw AC-3";
    }
    return res;
  }

  /* 10. APE, WavPack, TTA, TAK, Musepack */
  if (starts_with_bytes(b, "MAC ", 4)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::Ape;
    res.codec_name = "Monkey's Audio (APE)";
    res.container_name = "APE";
    res.lossless = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }
  if (starts_with_bytes(b, "wvpk", 4)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::WavPack;
    res.codec_name = "WavPack";
    res.container_name = "WavPack";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }
  if (starts_with_bytes(b, "TTA1", 4)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::Tta;
    res.codec_name = "True Audio (TTA)";
    res.container_name = "TTA";
    res.lossless = true;
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }
  if (starts_with_bytes(b, "tBaK", 4)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::Tak;
    res.codec_name = "TAK Lossless";
    res.container_name = "TAK";
    res.lossless = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }
  if (starts_with_bytes(b, "MPCK", 4) || starts_with_bytes(b, "MP+", 3)) {
    res.container = ContainerKind::RawBitstream;
    res.codec = AudioCodecFamily::Musepack;
    res.codec_name = "Musepack";
    res.container_name = "MPC";
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }

  /* 11. ASF / WMA GUID header */
  if (b.size() >= 4 && b[0] == 0x30 && b[1] == 0x26 && b[2] == 0xB2 && b[3] == 0x75) {
    res.container = ContainerKind::AsfWma;
    res.codec = AudioCodecFamily::Wma;
    res.codec_name = "Windows Media Audio (WMA)";
    res.container_name = "ASF";
    res.multichannel_capable = true;
    res.recommended_backend = DecoderBackend::FFmpegLibav;
    return res;
  }

  /* 12. ID3 / ADTS / MP3 frame sync */
  if (starts_with_bytes(b, "ID3", 3) ||
      (b.size() >= 2 && b[0] == 0xFF && (b[1] & 0xE0) == 0xE0)) {
    res.container = ContainerKind::Id3OrMpeg;
    if (ext == "aac" || ext == "adts" ||
        (b.size() >= 2 && b[0] == 0xFF && ((b[1] & 0xF6) == 0xF0))) {
      res.codec = AudioCodecFamily::Aac;
      res.codec_name = "AAC (ADTS)";
      res.recommended_backend = DecoderBackend::FFmpegLibav;
    } else {
      res.codec = AudioCodecFamily::Mp3;
      res.codec_name = "MPEG Audio (MP3)";
      res.recommended_backend = DecoderBackend::BuiltinFastPath;
    }
    res.container_name = "MPEG / ID3";
    return res;
  }

  /* 13. Fallback to extension table */
  AudioCodecFamily fallback = detect_codec_from_extension(ext);
  res.codec = fallback;
  res.recommended_backend = select_backend(fallback, PlatformTarget::LinuxDesktop, true);
  if (fallback != AudioCodecFamily::Unknown) {
    for (const auto &cap : all_codecs()) {
      if (cap.family == fallback) {
        res.codec_name = std::string(cap.display_name);
        res.container = cap.default_container;
        res.container_name = std::string(container_name(cap.default_container));
        res.lossless = cap.lossless;
        res.multichannel_capable = cap.supports_multichannel;
        break;
      }
    }
  }
  return res;
}

DecoderBackend CodecRegistry::select_backend(AudioCodecFamily codec,
                                             PlatformTarget platform,
                                             bool prefer_low_power_hw) {
  for (const auto &cap : all_codecs()) {
    if (cap.family == codec) {
      if (platform == PlatformTarget::AndroidMobile && prefer_low_power_hw) {
        return cap.android_backend;
      }
      return cap.linux_backend;
    }
  }
  return DecoderBackend::FFmpegLibav;
}

std::string_view CodecRegistry::backend_name(DecoderBackend backend) {
  switch (backend) {
    case DecoderBackend::BuiltinFastPath: return "BuiltinZeroAlloc";
    case DecoderBackend::OpusMultichannel: return "libopus-multichannel";
    case DecoderBackend::FFmpegLibav: return "FFmpeg-libav";
    case DecoderBackend::LibOpenMpt: return "libopenmpt";
    case DecoderBackend::LibGme: return "libgme";
    case DecoderBackend::AndroidMediaCodec: return "Android-MediaCodec";
  }
  return "FFmpeg-libav";
}

std::string_view CodecRegistry::container_name(ContainerKind kind) {
  switch (kind) {
    case ContainerKind::Unknown: return "Unknown";
    case ContainerKind::RawBitstream: return "Raw Bitstream";
    case ContainerKind::Id3OrMpeg: return "MPEG / ID3";
    case ContainerKind::FlacStream: return "FLAC";
    case ContainerKind::Ogg: return "Ogg";
    case ContainerKind::Mp4IsoBmff: return "MP4 / M4A";
    case ContainerKind::MatroskaWebm: return "Matroska / WebM";
    case ContainerKind::RiffWave: return "RIFF WAVE";
    case ContainerKind::Rf64Wave: return "RF64 WAVE";
    case ContainerKind::Aiff: return "AIFF";
    case ContainerKind::AppleCaf: return "Apple CAF";
    case ContainerKind::AsfWma: return "ASF / WMA";
    case ContainerKind::DsdDsf: return "DSF";
    case ContainerKind::DsdDff: return "DFF";
    case ContainerKind::MpegTs: return "MPEG-TS";
    case ContainerKind::Tracker: return "Tracker Module";
    case ContainerKind::GameChiptune: return "Retro Game Audio";
  }
  return "Unknown";
}

} // namespace koral
