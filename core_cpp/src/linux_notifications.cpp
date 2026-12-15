#include "koral/linux_notifications.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#if !defined(_WIN32) && !defined(__ANDROID__)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace koral {

namespace {

bool find_executable_in_path(const char *bin_name, std::string &out_path) {
  const char *path_env = std::getenv("PATH");
  if (!path_env || !bin_name) return false;
  std::istringstream iss(path_env);
  std::string dir;
  std::error_code ec;
  while (std::getline(iss, dir, ':')) {
    if (dir.empty()) continue;
    std::filesystem::path candidate = std::filesystem::path(dir) / bin_name;
    if (std::filesystem::exists(candidate, ec) && std::filesystem::is_regular_file(candidate, ec)) {
#if !defined(_WIN32) && !defined(__ANDROID__)
      if (::access(candidate.c_str(), X_OK) == 0) {
        out_path = candidate.string();
        return true;
      }
#endif
    }
  }
  return false;
}

const char *loop_status_str(MprisLoopStatus loop) {
  switch (loop) {
    case MprisLoopStatus::Track:
      return "Track";
    case MprisLoopStatus::Playlist:
      return "Playlist";
    case MprisLoopStatus::None:
    default:
      return "None";
  }
}

} // namespace

std::string LinuxMediaNotifier::sanitize_notification_text(const std::string &raw, size_t max_len) {
  std::string clean;
  clean.reserve(std::min(raw.size(), max_len));
  for (unsigned char ch : raw) {
    if (ch == '\0') break;
    if (ch < 0x20 || ch == 0x7F) {
      clean.push_back(' ');
      continue;
    }
    clean.push_back(static_cast<char>(ch));
    if (clean.size() >= max_len) break;
  }
  return clean;
}

LinuxNotificationCapabilities LinuxMediaNotifier::probe_environment() {
  LinuxNotificationCapabilities caps;
#if !defined(_WIN32) && !defined(__ANDROID__)
  const char *dbus = std::getenv("DBUS_SESSION_BUS_ADDRESS");
  caps.mpris2_bus_available = (dbus != nullptr && *dbus != '\0');
  caps.freedesktop_notify_available = find_executable_in_path("notify-send", caps.notify_binary);
  find_executable_in_path("gdbus", caps.gdbus_binary);
#endif
  return caps;
}

std::vector<std::string> LinuxMediaNotifier::build_notify_argv(const MprisTrackMetadata &meta,
                                                               const LinuxNotificationActionPrefs &prefs,
                                                               const std::string &summary_prefix) {
  std::string title = sanitize_notification_text(meta.title, 100);
  if (title.empty()) title = "Koral Offline Audio";
  std::string artist = sanitize_notification_text(meta.artist, 80);
  std::string album = sanitize_notification_text(meta.album, 80);

  std::string summary = sanitize_notification_text(summary_prefix, 32) + ": " + title;
  std::string body = artist;
  if (!album.empty()) {
    if (!body.empty()) body += " — ";
    body += album;
  }
  if (body.empty()) body = "100% Offline Audio Playback";

  std::vector<std::string> argv = {
      "notify-send",
      "--app-name=Koral Audio",
      "--icon=com.koral.audioplayer",
      "--category=music.playback",
      "--hint=string:desktop-entry:koral-audio",
  };

  for (const auto &action : prefs.action_order) {
    if (action == "like" && prefs.show_like) {
      argv.push_back(meta.liked ? "--action=like:Quitar Me gusta" : "--action=like:Me gusta");
    } else if (action == "prev") {
      argv.push_back("--action=prev:Anterior");
    } else if (action == "play_pause") {
      argv.push_back("--action=play_pause:Pausar/Reproducir");
    } else if (action == "next") {
      argv.push_back("--action=next:Siguiente");
    } else if (action == "shuffle" && prefs.show_shuffle) {
      argv.push_back(meta.shuffle ? "--action=shuffle:Aleatorio (On)" : "--action=shuffle:Aleatorio");
    } else if (action == "repeat" && prefs.show_repeat) {
      argv.push_back(std::string("--action=repeat:Repetir (") + loop_status_str(meta.loop_status) + ")");
    } else if (action == "seek_back_10s" && prefs.show_seek_10s) {
      argv.push_back("--action=seek_back_10s:-10s");
    } else if (action == "seek_fwd_10s" && prefs.show_seek_10s) {
      argv.push_back("--action=seek_fwd_10s:+10s");
    }
  }

  argv.push_back(summary);
  argv.push_back(body);
  return argv;
}

std::vector<std::string> LinuxMediaNotifier::build_notify_argv(const MprisTrackMetadata &meta,
                                                               const std::string &summary_prefix) {
  return build_notify_argv(meta, LinuxNotificationActionPrefs{}, summary_prefix);
}

std::string LinuxMediaNotifier::format_mpris2_snapshot(MprisPlaybackStatus status,
                                                       const MprisTrackMetadata &meta,
                                                       bool bluetooth_active,
                                                       const std::string &de_name,
                                                       const LinuxNotificationActionPrefs &prefs) {
  const char *status_str = (status == MprisPlaybackStatus::Playing) ? "Playing"
                         : (status == MprisPlaybackStatus::Paused)  ? "Paused"
                                                                    : "Stopped";
  std::ostringstream oss;
  oss << "org.mpris.MediaPlayer2.koral (" << sanitize_notification_text(de_name, 48) << ")\n"
      << "  PlaybackStatus: " << status_str << "\n"
      << "  Title: " << sanitize_notification_text(meta.title, 100) << "\n"
      << "  Artist: " << sanitize_notification_text(meta.artist, 80) << "\n"
      << "  Album: " << sanitize_notification_text(meta.album, 80) << "\n"
      << "  LengthUs: " << meta.length_us << "\n"
      << "  PositionUs: " << meta.position_us << "\n"
      << "  Liked: " << (meta.liked ? "true" : "false") << "\n"
      << "  Shuffle: " << (meta.shuffle ? "true" : "false") << "\n"
      << "  LoopStatus: " << loop_status_str(meta.loop_status) << "\n"
      << "  BluetoothRoute: " << (bluetooth_active ? "A2DP/AVRCP Active" : "Local DAC/PipeWire") << "\n"
      << "  NotificationControls: Like=" << (prefs.show_like ? "on" : "off")
      << " Shuffle=" << (prefs.show_shuffle ? "on" : "off")
      << " Repeat=" << (prefs.show_repeat ? "on" : "off")
      << " Seek10s=" << (prefs.show_seek_10s ? "on" : "off") << "\n"
      << "  Capabilities: CanPlay=true CanPause=true CanGoNext=true CanGoPrevious=true CanSeek=true"
      << (prefs.mpris_expose_loop_shuffle ? " CanControlLoop=true CanControlShuffle=true" : "");
  return oss.str();
}

bool LinuxMediaNotifier::send_desktop_notification(const MprisTrackMetadata &meta,
                                                   bool dry_run,
                                                   const LinuxNotificationActionPrefs &prefs) {
  auto caps = probe_environment();
  if (dry_run || !caps.freedesktop_notify_available || caps.notify_binary.empty()) {
    return false;
  }
#if !defined(_WIN32) && !defined(__ANDROID__)
  auto args = build_notify_argv(meta, prefs);
  std::vector<char *> c_argv;
  c_argv.reserve(args.size() + 1);
  for (auto &a : args) {
    c_argv.push_back(a.data());
  }
  c_argv.push_back(nullptr);

  pid_t pid = ::fork();
  if (pid == 0) {
    ::execv(caps.notify_binary.c_str(), c_argv.data());
    ::_exit(127);
  }
  if (pid > 0) {
    int status = 0;
    ::waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
  }
#endif
  return false;
}

} // namespace koral
