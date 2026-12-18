#pragma once

#include "koral/cue_parser.hpp"
#include "koral/playlist_io.hpp"
#include "koral/track.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace koral {

class LibraryStore;

enum class PlaylistExportFormat {
  M3u8,
  Pls,
  Xspf,
  Cue
};

struct OfflinePlaylist {
  uint64_t id = 0;
  std::string name;
  std::string source_file;
  bool dirty = false;
  std::vector<Track> tracks;
};

class PlaylistCueManager {
public:
  explicit PlaylistCueManager(LibraryStore *id_store = nullptr) : id_store_(id_store) {}
  void bind_library_store(LibraryStore *id_store) { id_store_ = id_store; }

  uint64_t create_playlist(const std::string &name);
  bool rename_playlist(uint64_t playlist_id, const std::string &new_name);
  bool delete_playlist(uint64_t playlist_id);

  OfflinePlaylist *find_playlist(uint64_t playlist_id);
  const OfflinePlaylist *find_playlist(uint64_t playlist_id) const;
  const OfflinePlaylist *find_playlist_by_source(const std::string &source_file) const;
  const std::vector<OfflinePlaylist> &playlists() const { return playlists_; }
  void clear();
  void restore_playlist(OfflinePlaylist playlist);

  bool add_track(uint64_t playlist_id, Track track);
  bool remove_track_at(uint64_t playlist_id, size_t index);
  bool move_track(uint64_t playlist_id, size_t from_idx, size_t to_idx);
  size_t deduplicate(uint64_t playlist_id);

  /* Expands a .cue text into virtual CueSubtrack items anchored to base_dir */
  static std::vector<Track> expand_cue_sheet(const CueSheet &sheet,
                                             const std::string &cue_sheet_path,
                                             const std::string &base_dir);

  /* Import offline playlist or .cue into a managed offline playlist */
  uint64_t import_from_text(const std::string &playlist_name,
                            const std::string &filename_or_ext,
                            const std::string &content,
                            const std::string &base_dir = "",
                            uint64_t container_duration_ms = 0);

  std::optional<std::string> export_playlist(uint64_t playlist_id,
                                             PlaylistExportFormat fmt) const;

  static std::string resolve_relative_media_path(const std::string &base_dir,
                                                 const std::string &ref_path);

private:
  LibraryStore *id_store_ = nullptr;
  uint64_t next_playlist_id_ = 1;
  uint64_t fallback_track_id_ = 1;
  std::vector<OfflinePlaylist> playlists_;
};

} // namespace koral
