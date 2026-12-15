#pragma once

#include "koral/track.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace koral {

enum class TagContainerFormat {
  Id3v2,
  VorbisComment,
  Mp4Itunes,
  ApeV2,
  Asf
};

struct ExtendedTags {
  std::string title;
  std::string artist;
  std::vector<std::string> artists;
  std::string album_artist;
  std::string album;
  std::string composer;
  std::string genre;
  std::vector<std::string> genres;
  std::string date;
  std::string label;
  std::string comment;
  std::string isrc;
  std::string copyright;
  std::string upc_barcode;
  std::string catalog_number;
  std::string language;
  std::string director;
  std::string remixer;
  ReleaseType release_type = ReleaseType::Unknown;
  ExplicitStatus explicit_status = ExplicitStatus::Unspecified;
  std::string title_sort;
  std::string artist_sort;
  std::string album_sort;
  uint32_t bpm = 0;
  uint32_t track_number = 0;
  uint32_t total_tracks = 0;
  uint32_t disc_number = 0;
  uint32_t total_discs = 0;
  std::string lyrics;
  std::string lyrics_synced;
  std::string mbid_track;
  std::string mbid_album;
  std::string mbid_artist;
};

struct TagEditPatch {
  std::optional<std::string> title;
  std::optional<std::string> artist;
  std::optional<std::vector<std::string>> artists;
  std::optional<std::string> album_artist;
  std::optional<std::string> album;
  std::optional<std::string> composer;
  std::optional<std::string> genre;
  std::optional<std::vector<std::string>> genres;
  std::optional<std::string> date;
  std::optional<std::string> label;
  std::optional<std::string> copyright;
  std::optional<std::string> upc_barcode;
  std::optional<std::string> catalog_number;
  std::optional<std::string> isrc;
  std::optional<std::string> remixer;
  std::optional<std::string> language;
  std::optional<std::string> comment;
  std::optional<ReleaseType> release_type;
  std::optional<ExplicitStatus> explicit_status;
  std::optional<uint32_t> track_number;
  std::optional<uint32_t> total_tracks;
  std::optional<uint32_t> disc_number;
  std::optional<uint32_t> total_discs;
  std::optional<uint32_t> bpm;
  std::optional<std::string> lyrics;
  std::optional<std::string> lyrics_synced;
};

class TagEditor {
public:
  static TagContainerFormat container_for_codec(AudioCodecFamily codec);
  static void apply_patch(Track &track, ExtendedTags &ext, const TagEditPatch &patch);
  static size_t apply_batch_patch(std::vector<Track *> &tracks, const TagEditPatch &patch);

  /* Parses key=value Vorbis comments directly from an offline FLAC streaminfo/vorbis metadata block */
  static std::unordered_map<std::string, std::string> parse_vorbis_comment_block(const std::vector<uint8_t> &block);
  static ExtendedTags parse_extended_vorbis_block(const std::vector<uint8_t> &block);
};

} // namespace koral
