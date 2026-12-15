#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace koral {

enum class SourceType {
  LocalFile,
  CueSubtrack,
  ArchiveEntry,
  RadioStream,
  Jellyfin,
  Plex,
  Subsonic
};

enum class AudioCodecFamily {
  Unknown,
  Mp3,
  Flac,
  Alac,
  Vorbis,
  Opus,
  Aac,
  Ac3,
  Eac3,
  Ac4,
  Dts,
  TrueHd,
  Wav,
  Aiff,
  Caf,
  Wma,
  Ape,
  WavPack,
  Tta,
  Tak,
  Musepack,
  Speex,
  Atrac,
  Dsd,
  TrackerModule,
  GameMusicEmu,
  MatroskaContainer,
  MpegTsContainer,
  VideoContainer
};

enum class ReleaseType {
  Unknown,
  Album,
  Ep,
  Single,
  Compilation,
  Live,
  Soundtrack,
  Remix,
  Audiobook
};

enum class ExplicitStatus {
  Unspecified,
  Clean,
  Explicit
};

struct Track {
  uint64_t id = 0;
  std::string path;
  std::string filename;
  std::string extension;
  std::string folder;

  std::string title;
  std::string artist;
  std::vector<std::string> artists;
  std::vector<std::string> featured_artists;
  std::string album;
  std::string album_artist;
  std::string composer;
  std::string remixer;
  std::string genre;
  std::vector<std::string> genres;
  std::string label;
  std::string copyright;
  std::string upc_barcode;
  std::string catalog_number;
  std::string language;
  std::string date;
  std::string comment;
  std::string isrc;
  ReleaseType release_type = ReleaseType::Unknown;
  ExplicitStatus explicit_status = ExplicitStatus::Unspecified;

  uint32_t track_number = 0;
  uint32_t total_tracks = 0;
  uint32_t disc_number = 0;
  uint32_t total_discs = 0;

  uint64_t duration_ms = 0;
  uint32_t bitrate_kbps = 0;
  uint32_t sample_rate = 44100;
  uint16_t bit_depth = 16;
  uint8_t channels = 2;

  std::string lyrics_plain;
  std::string lyrics_synced;
  int64_t lyric_offset_ms = 0;
  std::string cover_hash;

  float rg_track_gain = 0.0f;
  float rg_track_peak = 1.0f;
  float rg_album_gain = 0.0f;
  float rg_album_peak = 1.0f;
  bool rg_analyzed = false;

  std::string mbid_track;
  std::string mbid_album;
  std::string mbid_artist;

  uint32_t play_count = 0;
  uint32_t skip_count = 0;
  uint8_t rating = 0; /* 0..10 (half-stars) */
  bool loved = false;
  bool blocked = false;
  bool missing = false;

  /* CUE virtual subtrack offsets */
  std::string cue_sheet_path;
  uint64_t start_ms = 0;
  uint64_t end_ms = 0;

  SourceType source = SourceType::LocalFile;
  AudioCodecFamily codec = AudioCodecFamily::Unknown;
  uint64_t file_size_bytes = 0;
  std::string content_fingerprint;

  /* Background C++17 silence scanner & pre-analyzed acoustic profile */
  uint32_t leading_silence_ms = 0;
  uint32_t trailing_silence_ms = 0;
  uint32_t low_energy_tail_ms = 0;
  bool abrupt_ending = false;
  bool progressive_intro = false;
  bool has_reverb_tail = false;
  float integrated_lufs = -14.0f;
  bool silence_scanned = false;

  bool is_lossless() const {
    return codec == AudioCodecFamily::Flac || codec == AudioCodecFamily::Alac ||
           codec == AudioCodecFamily::Wav || codec == AudioCodecFamily::Aiff ||
           codec == AudioCodecFamily::Caf || codec == AudioCodecFamily::Ape ||
           codec == AudioCodecFamily::WavPack || codec == AudioCodecFamily::Tta ||
           codec == AudioCodecFamily::Tak || codec == AudioCodecFamily::TrueHd ||
           codec == AudioCodecFamily::Dsd;
  }
};

enum class AudioQualityTier {
  Unknown,
  Lossy,
  CdQuality,
  HiRes,
  DsdMaster,
  Surround,
  DolbyAtmos,
  TrackerChiptune
};

struct AudioQualityBadge {
  AudioQualityTier tier = AudioQualityTier::Unknown;
  std::string label;
  std::string tech_detail;
};

AudioCodecFamily detect_codec_from_extension(const std::string &ext);
AudioQualityBadge classify_track_quality(const Track &track);

std::vector<std::string> split_multi_tag_values(const std::string &raw, bool split_featuring = false);
ReleaseType parse_release_type(const std::string &raw);
std::string release_type_to_string(ReleaseType rt);
ExplicitStatus parse_explicit_status(const std::string &raw);
std::string explicit_status_to_string(ExplicitStatus ex);

} // namespace koral
