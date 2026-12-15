#pragma once

#include "koral/track.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace koral {

enum class ContainerKind {
  Unknown,
  RawBitstream,
  Id3OrMpeg,
  FlacStream,
  Ogg,
  Mp4IsoBmff,
  MatroskaWebm,
  RiffWave,
  Rf64Wave,
  Aiff,
  AppleCaf,
  AsfWma,
  DsdDsf,
  DsdDff,
  MpegTs,
  Tracker,
  GameChiptune
};

enum class DecoderBackend {
  BuiltinFastPath,   /* Zero-alloc C/C++ decoders: WAV/PCM, dr_flac/dr_mp3, DSF */
  OpusMultichannel,  /* libopus / opusfile with 5.1/7.1 channel mapping */
  FFmpegLibav,       /* libavformat + libavcodec (AC4, EAC3, AC3, ALAC, MKV, MP4, DTS, TrueHD, etc.) */
  LibOpenMpt,        /* Tracker modules */
  LibGme,            /* Retro console chiptunes */
  AndroidMediaCodec  /* Hardware-offload MediaCodec/MediaExtractor on Android API 26+ */
};

enum class PlatformTarget {
  LinuxDesktop,
  AndroidMobile
};

struct CodecCapability {
  std::string_view id;
  std::string_view display_name;
  AudioCodecFamily family;
  ContainerKind default_container;
  bool lossless;
  bool supports_multichannel;
  bool supports_gapless;
  uint8_t max_channels;
  DecoderBackend linux_backend;
  DecoderBackend android_backend;
};

struct MediaProbeResult {
  ContainerKind container = ContainerKind::Unknown;
  AudioCodecFamily codec = AudioCodecFamily::Unknown;
  std::string codec_name;
  std::string container_name;
  bool lossless = false;
  bool multichannel_capable = false;
  DecoderBackend recommended_backend = DecoderBackend::FFmpegLibav;
};

class CodecRegistry {
public:
  static const std::vector<CodecCapability> &all_codecs();
  static bool is_supported_extension(std::string_view ext_or_filename);

  /* Inspects raw file header bytes (zero I/O, safe on truncated spans) + extension hint */
  static MediaProbeResult probe_magic_header(std::span<const uint8_t> header_bytes,
                                             std::string_view ext_hint = "");

  static DecoderBackend select_backend(AudioCodecFamily codec,
                                       PlatformTarget platform,
                                       bool prefer_low_power_hw = true);

  static std::string_view backend_name(DecoderBackend backend);
  static std::string_view container_name(ContainerKind kind);
};

} // namespace koral
