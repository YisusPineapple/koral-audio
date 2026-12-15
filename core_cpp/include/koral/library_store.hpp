#pragma once

#include "koral/track.hpp"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace koral {

struct Playlist {
  uint64_t id = 0;
  std::string name;
  std::vector<uint64_t> track_ids;
  bool is_smart = false;
  std::string smart_dsl;
};

struct DuplicateGroup {
  std::string key;
  std::vector<uint64_t> track_ids;
};

struct LibraryRepairReport {
  size_t dangling_playlist_refs_removed = 0;
  size_t relocated_missing_tracks = 0;
  size_t missing_tracks_marked = 0;
};

class LibraryStore {
public:
  uint64_t add_track(Track track);
  Track *find_track(uint64_t id);
  const Track *find_track(uint64_t id) const;
  const std::vector<Track> &tracks() const { return tracks_; }
  std::vector<Track> &tracks_mut() { return tracks_; }

  uint64_t create_playlist(std::string name);
  Playlist *find_playlist(uint64_t id);
  const std::vector<Playlist> &playlists() const { return playlists_; }

  bool apply_silence_scan(uint64_t track_id,
                          uint32_t leading_ms,
                          uint32_t trailing_ms,
                          uint32_t low_energy_tail_ms,
                          bool abrupt_ending,
                          bool progressive_intro,
                          bool has_reverb_tail,
                          float integrated_lufs);

  bool apply_replaygain(uint64_t track_id,
                        float track_gain_db,
                        float track_peak,
                        float album_gain_db,
                        float album_peak);

  bool set_track_lyric_offset(uint64_t track_id, int64_t offset_ms);

  std::vector<DuplicateGroup> detect_duplicates() const;
  LibraryRepairReport repair_and_relocate(const std::unordered_map<std::string, std::string> &available_files_by_name);

  /* 100% offline atomic persistence (temp file + fsync + rename + backup rotation) */
  bool save_atomic(const std::string &state_file_path) const;
  bool load_atomic(const std::string &state_file_path);

private:
  uint64_t next_track_id_ = 1;
  uint64_t next_playlist_id_ = 1;
  std::vector<Track> tracks_;
  std::vector<Playlist> playlists_;
};

} // namespace koral
