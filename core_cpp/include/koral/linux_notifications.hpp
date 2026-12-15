#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace koral {

enum class MprisPlaybackStatus : uint8_t {
  Stopped = 0,
  Playing = 1,
  Paused = 2
};

enum class MprisLoopStatus : uint8_t {
  None = 0,
  Track = 1,
  Playlist = 2
};

struct MprisTrackMetadata {
  std::string track_id = "/org/koral/audioplayer/track/0";
  std::string title = "Koral Offline Audio";
  std::string artist = "Unknown Artist";
  std::string album = "Offline Library";
  int64_t length_us = 0;
  int64_t position_us = 0;
  double rate = 1.0;
  bool liked = false;
  bool shuffle = false;
  MprisLoopStatus loop_status = MprisLoopStatus::None;
};

struct LinuxNotificationActionPrefs {
  bool show_like = true;
  bool show_shuffle = true;
  bool show_repeat = true;
  bool show_seek_10s = false;
  bool mpris_expose_loop_shuffle = true;
  std::vector<std::string> action_order = {"like", "prev", "play_pause", "next", "repeat", "shuffle"};
};

struct LinuxNotificationCapabilities {
  bool mpris2_bus_available = false;
  bool freedesktop_notify_available = false;
  std::string bus_name = "org.mpris.MediaPlayer2.koral";
  std::string notify_binary;
  std::string gdbus_binary;
};

class LinuxMediaNotifier {
public:
  static std::string sanitize_notification_text(const std::string &raw, size_t max_len = 140);
  static LinuxNotificationCapabilities probe_environment();
  static std::vector<std::string> build_notify_argv(const MprisTrackMetadata &meta,
                                                    const LinuxNotificationActionPrefs &prefs,
                                                    const std::string &summary_prefix = "Koral Audio");
  static std::vector<std::string> build_notify_argv(const MprisTrackMetadata &meta,
                                                    const std::string &summary_prefix = "Koral Audio");
  static std::string format_mpris2_snapshot(MprisPlaybackStatus status,
                                            const MprisTrackMetadata &meta,
                                            bool bluetooth_active,
                                            const std::string &de_name,
                                            const LinuxNotificationActionPrefs &prefs = {});
  static bool send_desktop_notification(const MprisTrackMetadata &meta,
                                        bool dry_run = false,
                                        const LinuxNotificationActionPrefs &prefs = {});
};

} // namespace koral
