#include "koral/playlist_cue_manager.hpp"
#include "koral/library_store.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_set>

namespace fs = std::filesystem;

namespace koral {

namespace {

std::string to_lower_str(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string trim_slash(const std::string &s) {
  std::string out = s;
  std::replace(out.begin(), out.end(), '\\', '/');
  return out;
}

} // namespace

uint64_t PlaylistCueManager::create_playlist(const std::string &name) {
  OfflinePlaylist pl;
  pl.id = next_playlist_id_++;
  pl.name = name.empty() ? ("Playlist " + std::to_string(pl.id)) : name;
  pl.dirty = true;
  playlists_.push_back(std::move(pl));
  return playlists_.back().id;
}

bool PlaylistCueManager::rename_playlist(uint64_t playlist_id, const std::string &new_name) {
  OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl || new_name.empty()) return false;
  pl->name = new_name;
  pl->dirty = true;
  return true;
}

bool PlaylistCueManager::delete_playlist(uint64_t playlist_id) {
  auto it = std::remove_if(playlists_.begin(), playlists_.end(),
                           [playlist_id](const OfflinePlaylist &p) { return p.id == playlist_id; });
  if (it == playlists_.end()) return false;
  playlists_.erase(it, playlists_.end());
  return true;
}

OfflinePlaylist *PlaylistCueManager::find_playlist(uint64_t playlist_id) {
  for (auto &pl : playlists_) {
    if (pl.id == playlist_id) return &pl;
  }
  return nullptr;
}

const OfflinePlaylist *PlaylistCueManager::find_playlist(uint64_t playlist_id) const {
  for (const auto &pl : playlists_) {
    if (pl.id == playlist_id) return &pl;
  }
  return nullptr;
}

void PlaylistCueManager::clear() {
  playlists_.clear();
  next_playlist_id_ = 1;
}

void PlaylistCueManager::restore_playlist(OfflinePlaylist playlist) {
  if (playlist.id == 0) {
    playlist.id = next_playlist_id_++;
  } else if (playlist.id >= next_playlist_id_) {
    next_playlist_id_ = playlist.id + 1;
  }
  playlists_.push_back(std::move(playlist));
}

const OfflinePlaylist *PlaylistCueManager::find_playlist_by_source(const std::string &source_file) const {
  const std::string norm_target = LibraryStore::normalize_track_path(source_file);
  for (const auto &pl : playlists_) {
    if (!pl.source_file.empty() &&
        LibraryStore::normalize_track_path(pl.source_file) == norm_target) {
      return &pl;
    }
  }
  return nullptr;
}

bool PlaylistCueManager::add_track(uint64_t playlist_id, Track track) {
  OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl) return false;
  if (track.id == 0) {
    track.id = id_store_ ? id_store_->allocate_track_id() : fallback_track_id_++;
  }
  if (track.codec == AudioCodecFamily::Unknown && !track.extension.empty()) {
    track.codec = detect_codec_from_extension(track.extension);
  }
  pl->tracks.push_back(std::move(track));
  pl->dirty = true;
  return true;
}

bool PlaylistCueManager::remove_track_at(uint64_t playlist_id, size_t index) {
  OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl || index >= pl->tracks.size()) return false;
  pl->tracks.erase(pl->tracks.begin() + static_cast<std::ptrdiff_t>(index));
  pl->dirty = true;
  return true;
}

bool PlaylistCueManager::move_track(uint64_t playlist_id, size_t from_idx, size_t to_idx) {
  OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl || from_idx >= pl->tracks.size() || to_idx >= pl->tracks.size()) return false;
  if (from_idx == to_idx) return true;
  Track moved = std::move(pl->tracks[from_idx]);
  pl->tracks.erase(pl->tracks.begin() + static_cast<std::ptrdiff_t>(from_idx));
  pl->tracks.insert(pl->tracks.begin() + static_cast<std::ptrdiff_t>(to_idx), std::move(moved));
  pl->dirty = true;
  return true;
}

size_t PlaylistCueManager::deduplicate(uint64_t playlist_id) {
  OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl) return 0;
  std::unordered_set<std::string> seen;
  size_t removed = 0;
  std::vector<Track> unique;
  unique.reserve(pl->tracks.size());
  for (auto &t : pl->tracks) {
    std::string key = t.path + "|" + std::to_string(t.start_ms) + "|" + std::to_string(t.end_ms);
    if (seen.insert(std::move(key)).second) {
      unique.push_back(std::move(t));
    } else {
      removed++;
    }
  }
  if (removed > 0) {
    pl->tracks = std::move(unique);
    pl->dirty = true;
  }
  return removed;
}

std::string PlaylistCueManager::resolve_relative_media_path(const std::string &base_dir,
                                                            const std::string &ref_path) {
  std::string clean_ref = trim_slash(ref_path);
  if (clean_ref.empty()) return "";
  if (clean_ref.front() == '/' || (clean_ref.size() > 2 && clean_ref[1] == ':')) {
    return clean_ref;
  }
  if (base_dir.empty()) {
    return clean_ref;
  }
  fs::path p = fs::path(trim_slash(base_dir)) / fs::path(clean_ref);
  return p.lexically_normal().generic_string();
}

std::vector<Track> PlaylistCueManager::expand_cue_sheet(const CueSheet &sheet,
                                                        const std::string &cue_sheet_path,
                                                        const std::string &base_dir) {
  std::vector<Track> out;
  out.reserve(sheet.tracks.size());
  for (const auto &entry : sheet.tracks) {
    Track t;
    t.source = SourceType::CueSubtrack;
    t.cue_sheet_path = cue_sheet_path;
    t.path = resolve_relative_media_path(base_dir, entry.file_ref);
    fs::path fp(t.path);
    t.filename = fp.filename().string();
    t.extension = fp.extension().string();
    t.folder = fp.parent_path().filename().string();
    t.codec = detect_codec_from_extension(t.extension);

    t.title = entry.title.empty() ? ("Track " + std::to_string(entry.track_number)) : entry.title;
    t.artist = entry.performer.empty() ? sheet.album_performer : entry.performer;
    t.album = sheet.album_title;
    t.album_artist = sheet.album_performer;
    t.genre = sheet.genre;
    t.date = sheet.date;
    t.isrc = entry.isrc;
    t.track_number = entry.track_number;
    t.total_tracks = static_cast<uint32_t>(sheet.tracks.size());
    t.start_ms = entry.index01_ms;
    t.end_ms = entry.end_ms;
    if (entry.end_ms > entry.index01_ms) {
      t.duration_ms = entry.end_ms - entry.index01_ms;
    }
    out.push_back(std::move(t));
  }
  return out;
}

uint64_t PlaylistCueManager::import_from_text(const std::string &playlist_name,
                                              const std::string &filename_or_ext,
                                              const std::string &content,
                                              const std::string &base_dir,
                                              uint64_t container_duration_ms) {
  uint64_t pid = create_playlist(playlist_name);
  OfflinePlaylist *pl = find_playlist(pid);
  if (!pl) return 0;
  pl->source_file = filename_or_ext;

  std::string lower = to_lower_str(filename_or_ext);
  bool is_cue = (lower == "cue" || lower == ".cue" ||
                 (lower.size() >= 4 && lower.rfind(".cue") == lower.size() - 4));
  bool is_pls = (lower == "pls" || lower == ".pls" ||
                 (lower.size() >= 4 && lower.rfind(".pls") == lower.size() - 4));
  bool is_xspf = (lower == "xspf" || lower == ".xspf" ||
                  (lower.size() >= 5 && lower.rfind(".xspf") == lower.size() - 5));

  if (is_cue) {
    CueSheet sheet = CueParser::parse(content, container_duration_ms);
    if (playlist_name.empty() && !sheet.album_title.empty()) {
      pl->name = sheet.album_title;
    }
    auto expanded = expand_cue_sheet(sheet, filename_or_ext, base_dir);
    for (auto &t : expanded) {
      add_track(pid, std::move(t));
    }
    return pid;
  }

  std::vector<ImportedPlaylistItem> items;
  if (is_pls) {
    items = PlaylistIO::parse_pls(content);
  } else if (is_xspf) {
    items = PlaylistIO::parse_xspf(content);
  } else {
    items = PlaylistIO::parse_m3u(content);
  }

  for (size_t i = 0; i < items.size(); ++i) {
    Track t;
    t.source = SourceType::LocalFile;
    t.path = resolve_relative_media_path(base_dir, items[i].path);
    fs::path fp(t.path);
    t.filename = fp.filename().string();
    t.extension = fp.extension().string();
    t.codec = detect_codec_from_extension(t.extension);
    t.title = items[i].title.empty() ? fp.stem().string() : items[i].title;
    t.track_number = static_cast<uint32_t>(i + 1);
    if (items[i].duration_sec > 0) {
      t.duration_ms = static_cast<uint64_t>(items[i].duration_sec) * 1000ULL;
    }
    add_track(pid, std::move(t));
  }
  return pid;
}

std::optional<std::string> PlaylistCueManager::export_playlist(uint64_t playlist_id,
                                                               PlaylistExportFormat fmt) const {
  const OfflinePlaylist *pl = find_playlist(playlist_id);
  if (!pl) return std::nullopt;

  if (fmt == PlaylistExportFormat::Cue) {
    CueSheet sheet;
    sheet.album_title = pl->name;
    for (size_t i = 0; i < pl->tracks.size(); ++i) {
      const Track &t = pl->tracks[i];
      if (sheet.album_performer.empty() && !t.album_artist.empty()) {
        sheet.album_performer = t.album_artist;
      }
      if (sheet.genre.empty() && !t.genre.empty()) sheet.genre = t.genre;
      if (sheet.date.empty() && !t.date.empty()) sheet.date = t.date;

      CueTrackEntry entry;
      entry.track_number = t.track_number > 0 ? t.track_number : static_cast<uint32_t>(i + 1);
      entry.title = t.title;
      entry.performer = t.artist;
      entry.isrc = t.isrc;
      entry.file_ref = t.path.empty() ? t.filename : t.path;
      entry.file_type = "WAVE";
      entry.index01_ms = t.start_ms;
      entry.end_ms = t.end_ms;
      sheet.tracks.push_back(std::move(entry));
    }
    return CueParser::serialize(sheet);
  }

  std::vector<ImportedPlaylistItem> items;
  items.reserve(pl->tracks.size());
  for (const auto &t : pl->tracks) {
    ImportedPlaylistItem it;
    it.path = t.path;
    it.title = t.artist.empty() ? t.title : (t.artist + " - " + t.title);
    it.duration_sec = t.duration_ms > 0 ? static_cast<int64_t>(t.duration_ms / 1000ULL) : -1;
    items.push_back(std::move(it));
  }

  switch (fmt) {
    case PlaylistExportFormat::M3u8:
      return PlaylistIO::export_m3u8(items);
    case PlaylistExportFormat::Pls:
      return PlaylistIO::export_pls(items);
    case PlaylistExportFormat::Xspf:
      return PlaylistIO::export_xspf(items, pl->name);
    case PlaylistExportFormat::Cue:
      return std::nullopt;
  }
  return std::nullopt;
}

} // namespace koral
