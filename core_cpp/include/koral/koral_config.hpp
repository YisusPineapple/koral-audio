#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace koral {

enum class ArchiveKind {
  None,
  Zip,
  Rar,
  SevenZip
};

struct FolderWatchDiff {
  std::vector<std::string> added_files;
  std::vector<std::string> removed_files;
  std::vector<std::string> preserved_order_files;
};

struct ThemePreset {
  std::string name;
  std::string bg_hex;
  std::string panel_hex;
  std::string accent_hex;
  std::string text_hex;
  bool dark_mode = true;
};

class KoralConfig {
public:
  std::unordered_map<std::string, std::string> settings;
  std::unordered_map<std::string, std::string> key_bindings; /* input.txt actions */

  static KoralConfig defaults();
  void parse_conf(const std::string &conf_text);
  std::string serialize_conf() const;

  void parse_input_txt(const std::string &input_text);
  std::string action_for_shortcut(const std::string &shortcut) const;

  static std::vector<ThemePreset> builtin_themes();
  static ArchiveKind detect_archive_extension(const std::string &path);
  static bool is_safe_archive_entry_path(const std::string &entry_path);

  /* Mirrors t_folder_watch.py: syncs watched folder while preserving existing playlist order */
  static FolderWatchDiff diff_watched_folder(const std::vector<std::string> &previous_ordered,
                                             const std::vector<std::string> &current_disk_files);
};

} // namespace koral
