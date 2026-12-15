#include "koral/tag_editor.hpp"
#include <algorithm>
#include <cctype>

namespace koral {

TagContainerFormat TagEditor::container_for_codec(AudioCodecFamily codec) {
  switch (codec) {
    case AudioCodecFamily::Flac:
    case AudioCodecFamily::Vorbis:
    case AudioCodecFamily::Opus:
      return TagContainerFormat::VorbisComment;
    case AudioCodecFamily::Aac:
      return TagContainerFormat::Mp4Itunes;
    case AudioCodecFamily::Ape:
    case AudioCodecFamily::WavPack:
      return TagContainerFormat::ApeV2;
    case AudioCodecFamily::Wma:
      return TagContainerFormat::Asf;
    default:
      return TagContainerFormat::Id3v2;
  }
}

void TagEditor::apply_patch(Track &track, ExtendedTags &ext, const TagEditPatch &patch) {
  if (patch.title.has_value()) {
    track.title = *patch.title;
    ext.title = *patch.title;
  }
  if (patch.artists.has_value()) {
    track.artists = *patch.artists;
    ext.artists = *patch.artists;
    if (!patch.artist.has_value() && !track.artists.empty()) {
      std::string joined;
      for (size_t i = 0; i < track.artists.size(); ++i) {
        if (i > 0) joined += "; ";
        joined += track.artists[i];
      }
      track.artist = joined;
      ext.artist = joined;
    }
  }
  if (patch.artist.has_value()) {
    track.artist = *patch.artist;
    ext.artist = *patch.artist;
    if (!patch.artists.has_value()) {
      track.artists = split_multi_tag_values(*patch.artist, true);
      ext.artists = track.artists;
    }
  }
  if (patch.album_artist.has_value()) {
    track.album_artist = *patch.album_artist;
    ext.album_artist = *patch.album_artist;
  }
  if (patch.album.has_value()) {
    track.album = *patch.album;
    ext.album = *patch.album;
  }
  if (patch.composer.has_value()) {
    track.composer = *patch.composer;
    ext.composer = *patch.composer;
  }
  if (patch.genres.has_value()) {
    track.genres = *patch.genres;
    ext.genres = *patch.genres;
    if (!patch.genre.has_value() && !track.genres.empty()) {
      std::string joined;
      for (size_t i = 0; i < track.genres.size(); ++i) {
        if (i > 0) joined += "; ";
        joined += track.genres[i];
      }
      track.genre = joined;
      ext.genre = joined;
    }
  }
  if (patch.genre.has_value()) {
    track.genre = *patch.genre;
    ext.genre = *patch.genre;
    if (!patch.genres.has_value()) {
      track.genres = split_multi_tag_values(*patch.genre, false);
      ext.genres = track.genres;
    }
  }
  if (patch.date.has_value()) {
    track.date = *patch.date;
    ext.date = *patch.date;
  }
  if (patch.label.has_value()) {
    track.label = *patch.label;
    ext.label = *patch.label;
  }
  if (patch.copyright.has_value()) {
    track.copyright = *patch.copyright;
    ext.copyright = *patch.copyright;
  }
  if (patch.upc_barcode.has_value()) {
    track.upc_barcode = *patch.upc_barcode;
    ext.upc_barcode = *patch.upc_barcode;
  }
  if (patch.catalog_number.has_value()) {
    track.catalog_number = *patch.catalog_number;
    ext.catalog_number = *patch.catalog_number;
  }
  if (patch.isrc.has_value()) {
    track.isrc = *patch.isrc;
    ext.isrc = *patch.isrc;
  }
  if (patch.remixer.has_value()) {
    track.remixer = *patch.remixer;
    ext.remixer = *patch.remixer;
  }
  if (patch.language.has_value()) {
    track.language = *patch.language;
    ext.language = *patch.language;
  }
  if (patch.comment.has_value()) {
    track.comment = *patch.comment;
    ext.comment = *patch.comment;
  }
  if (patch.release_type.has_value()) {
    track.release_type = *patch.release_type;
    ext.release_type = *patch.release_type;
  }
  if (patch.explicit_status.has_value()) {
    track.explicit_status = *patch.explicit_status;
    ext.explicit_status = *patch.explicit_status;
  }
  if (patch.track_number.has_value()) {
    track.track_number = *patch.track_number;
    ext.track_number = *patch.track_number;
  }
  if (patch.total_tracks.has_value()) {
    track.total_tracks = *patch.total_tracks;
    ext.total_tracks = *patch.total_tracks;
  }
  if (patch.disc_number.has_value()) {
    track.disc_number = *patch.disc_number;
    ext.disc_number = *patch.disc_number;
  }
  if (patch.total_discs.has_value()) {
    track.total_discs = *patch.total_discs;
    ext.total_discs = *patch.total_discs;
  }
  if (patch.bpm.has_value()) {
    ext.bpm = *patch.bpm;
  }
  if (patch.lyrics.has_value()) {
    track.lyrics_plain = *patch.lyrics;
    ext.lyrics = *patch.lyrics;
  }
  if (patch.lyrics_synced.has_value()) {
    track.lyrics_synced = *patch.lyrics_synced;
    ext.lyrics_synced = *patch.lyrics_synced;
  }
}

size_t TagEditor::apply_batch_patch(std::vector<Track *> &tracks, const TagEditPatch &patch) {
  size_t modified = 0;
  for (Track *t : tracks) {
    if (!t) continue;
    ExtendedTags dummy;
    apply_patch(*t, dummy, patch);
    modified++;
  }
  return modified;
}

static uint32_t read_le32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

std::unordered_map<std::string, std::string> TagEditor::parse_vorbis_comment_block(
    const std::vector<uint8_t> &block) {
  std::unordered_map<std::string, std::string> tags;
  if (block.size() < 8) return tags;

  size_t off = 0;
  uint32_t vendor_len = read_le32(&block[off]);
  off += 4;
  if (vendor_len > block.size() - off || (block.size() - off - vendor_len) < 4) return tags;
  off += vendor_len;

  uint32_t raw_count = read_le32(&block[off]);
  off += 4;
  uint32_t count = std::min<uint32_t>(raw_count, 4096U);

  for (uint32_t i = 0; i < count; ++i) {
    if (block.size() - off < 4) break;
    uint32_t len = read_le32(&block[off]);
    off += 4;
    if (len > block.size() - off || len > 1048576U) break;
    std::string entry(reinterpret_cast<const char *>(&block[off]), len);
    off += len;

    size_t eq = entry.find('=');
    if (eq != std::string::npos) {
      std::string k = entry.substr(0, eq);
      std::transform(k.begin(), k.end(), k.begin(),
                     [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
      std::string v = entry.substr(eq + 1);
      if (tags.contains(k) && !v.empty()) {
        tags[k] += "; " + v;
      } else {
        tags[k] = std::move(v);
      }
    }
  }
  return tags;
}

ExtendedTags TagEditor::parse_extended_vorbis_block(const std::vector<uint8_t> &block) {
  ExtendedTags ext;
  auto map = parse_vorbis_comment_block(block);
  auto get = [&](const char *k) -> std::string {
    auto it = map.find(k);
    return it != map.end() ? it->second : "";
  };
  ext.title = get("TITLE");
  ext.artist = get("ARTIST");
  ext.artists = split_multi_tag_values(ext.artist, true);
  ext.album_artist = get("ALBUMARTIST");
  if (ext.album_artist.empty()) ext.album_artist = get("ALBUM ARTIST");
  ext.album = get("ALBUM");
  ext.composer = get("COMPOSER");
  ext.genre = get("GENRE");
  ext.genres = split_multi_tag_values(ext.genre, false);
  ext.date = get("DATE");
  if (ext.date.empty()) ext.date = get("YEAR");
  ext.label = get("LABEL");
  if (ext.label.empty()) ext.label = get("PUBLISHER");
  ext.copyright = get("COPYRIGHT");
  ext.upc_barcode = get("UPC");
  if (ext.upc_barcode.empty()) ext.upc_barcode = get("BARCODE");
  ext.catalog_number = get("CATALOGNUMBER");
  ext.isrc = get("ISRC");
  ext.remixer = get("REMIXER");
  ext.language = get("LANGUAGE");
  ext.comment = get("COMMENT");
  ext.lyrics = get("UNSYNCEDLYRICS");
  if (ext.lyrics.empty()) ext.lyrics = get("LYRICS");
  ext.release_type = parse_release_type(get("RELEASETYPE"));
  std::string exp_raw = get("EXPLICIT");
  if (exp_raw.empty()) exp_raw = get("ITUNESADVISORY");
  ext.explicit_status = parse_explicit_status(exp_raw);

  auto parse_u32 = [](const std::string &s) -> uint32_t {
    if (s.empty()) return 0;
    try { return static_cast<uint32_t>(std::stoul(s)); } catch (...) { return 0; }
  };
  ext.track_number = parse_u32(get("TRACKNUMBER"));
  ext.total_tracks = parse_u32(get("TRACKTOTAL"));
  if (ext.total_tracks == 0) ext.total_tracks = parse_u32(get("TOTALTRACKS"));
  ext.disc_number = parse_u32(get("DISCNUMBER"));
  ext.total_discs = parse_u32(get("DISCTOTAL"));
  if (ext.total_discs == 0) ext.total_discs = parse_u32(get("TOTALDISCS"));
  ext.bpm = parse_u32(get("BPM"));
  return ext;
}

} // namespace koral
