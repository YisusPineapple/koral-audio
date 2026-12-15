#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace koral {

struct ImportedPlaylistItem {
  std::string path;
  std::string title;
  int64_t duration_sec = -1;
};

class PlaylistIO {
public:
  static std::vector<ImportedPlaylistItem> parse_m3u(const std::string &content);
  static std::vector<ImportedPlaylistItem> parse_pls(const std::string &content);
  static std::vector<ImportedPlaylistItem> parse_xspf(const std::string &content);

  static std::string export_m3u8(const std::vector<ImportedPlaylistItem> &items);
  static std::string export_pls(const std::vector<ImportedPlaylistItem> &items);
  static std::string export_xspf(const std::vector<ImportedPlaylistItem> &items,
                                 const std::string &playlist_title = "Koral Playlist");
};

} // namespace koral
