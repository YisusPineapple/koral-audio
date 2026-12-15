#include "koral/koral_config.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_set>

namespace koral {

static std::string trim_cfg(std::string s) {
  auto ns = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), ns));
  s.erase(std::find_if(s.rbegin(), s.rend(), ns).base(), s.end());
  return s;
}

KoralConfig KoralConfig::defaults() {
  KoralConfig c;
  c.settings = {
      {"audio_backend", "auto"},
      {"gapless", "true"},
      {"crossfade_ms", "0"},
      {"low_spec_mode", "false"},
      {"ring_buffer_sec", "4"},
      {"ring_buffer_ms", "4000"},
      {"audio_period_frames", "512"},
      {"audio_period_count", "3"},
      {"decode_chunk_frames", "2048"},
      {"memory_pool_mb", "16"},
      {"lock_audio_buffers", "false"},
      {"flush_denormals_ftz", "true"},
      {"posix_sched_policy", "sched_rr"},
      {"posix_rt_priority", "65"},
      {"posix_nice_level", "-15"},
      {"cpu_core_affinity", "performance_cores"},
      {"android_oboe_perf_mode", "low_latency"},
      {"android_oboe_sharing_mode", "shared"},
      {"android_mmap_burst_frames", "128"},
      {"target_bit_perfect", "false"},
      {"allow_direct_dsd", "false"},
      {"replaygain_mode", "auto"},
      {"show_quality_badge", "true"},
      {"show_codec", "true"},
      {"show_bitrate", "true"},
      {"show_sample_rate", "true"},
      {"show_channels", "true"},
      {"show_replaygain_badge", "true"},
      {"mpris2_enabled", "true"},
      {"desktop_notifications_on_track_change", "true"},
      {"android_lockscreen_controls", "true"},
      {"linux_tray_backend", "status_notifier"},
      {"player_font", "plus_jakarta"},
      {"notif_enabled", "true"},
      {"notif_lockscreen_art", "true"},
      {"notif_progress_seekbar", "true"},
      {"notif_compact_slots", "5"},
      {"notif_show_like", "true"},
      {"notif_show_shuffle", "true"},
      {"notif_show_repeat", "true"},
      {"notif_show_seek_10s", "false"},
      {"notif_action_order", "like,prev,play_pause,next,repeat,shuffle"},
      {"notif_mpris_loop_shuffle", "true"},
      {"bt_auto_play_connect", "false"},
      {"bt_auto_pause_disconnect", "true"},
      {"bt_preferred_codec", "auto"},
      {"bt_absolute_volume", "false"},
      {"bt_push_avrcp_metadata", "true"},
      {"bt_latency_compensation_ms", "140"},
      {"lyrics_animation_style", "spring_karaoke"},
      {"lyrics_focus_blur_px", "1.5"},
      {"lyrics_show_blur_focus", "true"},
      {"gesture_double_tap_left", "seek_back_10s"},
      {"gesture_double_tap_center", "play_pause"},
      {"gesture_double_tap_right", "seek_fwd_10s"},
      {"gesture_swipe_horizontal", "next_prev"},
      {"theme", "Carbon"},
      {"dynamic_art_theme", "true"},
      {"software_render", "false"},
      {"offline_only", "true"}
  };
  c.key_bindings = {
      {"Space", "play_pause"},
      {"Alt+ArrowRight", "next_track"},
      {"Alt+ArrowLeft", "prev_track"},
      {"ArrowRight", "seek_forward_5s"},
      {"ArrowLeft", "seek_back_5s"},
      {"ArrowUp", "volume_up"},
      {"ArrowDown", "volume_down"},
      {"M", "toggle_mute"},
      {"Ctrl+L", "toggle_favorite"},
      {"F", "toggle_lyrics"},
      {"Ctrl+F", "search"},
      {"Ctrl+E", "toggle_eq"}
  };
  return c;
}

void KoralConfig::parse_conf(const std::string &conf_text) {
  std::istringstream iss(conf_text);
  std::string line;
  while (std::getline(iss, line)) {
    line = trim_cfg(line);
    if (line.empty() || line[0] == '#') continue;
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = trim_cfg(line.substr(0, eq));
    std::string v = trim_cfg(line.substr(eq + 1));
    if (!k.empty()) settings[k] = v;
  }
}

std::string KoralConfig::serialize_conf() const {
  std::vector<std::string> keys;
  for (const auto &kv : settings) keys.push_back(kv.first);
  std::sort(keys.begin(), keys.end());
  std::ostringstream oss;
  for (const auto &k : keys) {
    oss << k << " = " << settings.at(k) << "\n";
  }
  return oss.str();
}

void KoralConfig::parse_input_txt(const std::string &input_text) {
  std::istringstream iss(input_text);
  std::string line;
  while (std::getline(iss, line)) {
    line = trim_cfg(line);
    if (line.empty() || line[0] == '#') continue;
    size_t sp = line.find_first_of(" \t=");
    if (sp == std::string::npos) continue;
    std::string action = trim_cfg(line.substr(0, sp));
    std::string key = trim_cfg(line.substr(sp + 1));
    if (!key.empty() && key[0] == '=') key = trim_cfg(key.substr(1));
    if (!action.empty() && !key.empty()) {
      key_bindings[key] = action;
    }
  }
}

std::string KoralConfig::action_for_shortcut(const std::string &shortcut) const {
  auto it = key_bindings.find(shortcut);
  return (it != key_bindings.end()) ? it->second : "";
}

std::vector<ThemePreset> KoralConfig::builtin_themes() {
  return {
      {"Ash", "#1b1d21", "#24272c", "#7c8ea6", "#e4e6eb", true},
      {"Astro", "#0d1117", "#161b22", "#58a6ff", "#e6edf3", true},
      {"Carbon", "#141416", "#1d1d21", "#e25822", "#ececef", true},
      {"High Contrast Dark", "#000000", "#111111", "#ffd400", "#ffffff", true},
      {"Lavender Light", "#f4f2f8", "#ffffff", "#6d4aff", "#1d1a27", false},
      {"Neon Love", "#120c18", "#1d1426", "#ff3b8d", "#f5eafc", true},
      {"Sky", "#eef4f9", "#ffffff", "#0284c7", "#0f172a", false},
      {"Turbo", "#101418", "#192028", "#22c55e", "#f1f5f9", true}
  };
}

ArchiveKind KoralConfig::detect_archive_extension(const std::string &path) {
  std::string lower = path;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (lower.size() >= 4 && lower.rfind(".zip") == lower.size() - 4) return ArchiveKind::Zip;
  if (lower.size() >= 4 && lower.rfind(".rar") == lower.size() - 4) return ArchiveKind::Rar;
  if (lower.size() >= 3 && lower.rfind(".7z") == lower.size() - 3) return ArchiveKind::SevenZip;
  return ArchiveKind::None;
}

bool KoralConfig::is_safe_archive_entry_path(const std::string &entry_path) {
  if (entry_path.empty() || entry_path.front() == '/' || entry_path.front() == '\\') {
    return false;
  }
  if (entry_path.find("..") != std::string::npos) return false;
  if (entry_path.find('\0') != std::string::npos) return false;
  return true;
}

FolderWatchDiff KoralConfig::diff_watched_folder(const std::vector<std::string> &previous_ordered,
                                                 const std::vector<std::string> &current_disk_files) {
  FolderWatchDiff diff;
  std::unordered_set<std::string> disk_set(current_disk_files.begin(), current_disk_files.end());
  std::unordered_set<std::string> prev_set(previous_ordered.begin(), previous_ordered.end());

  for (const auto &p : previous_ordered) {
    if (disk_set.contains(p)) {
      diff.preserved_order_files.push_back(p);
    } else {
      diff.removed_files.push_back(p);
    }
  }
  std::vector<std::string> sorted_disk = current_disk_files;
  std::sort(sorted_disk.begin(), sorted_disk.end());
  for (const auto &f : sorted_disk) {
    if (!prev_set.contains(f)) {
      diff.added_files.push_back(f);
      diff.preserved_order_files.push_back(f);
    }
  }
  return diff;
}

} // namespace koral
