#include "phazor_ng.h"
#include "koral/art_theme.hpp"
#include "koral/codec_registry.hpp"
#include "koral/cue_parser.hpp"
#include "koral/layout_engine.hpp"
#include "koral/library_store.hpp"
#include "koral/lrc_parser.hpp"
#include "koral/playlist_cue_manager.hpp"
#include "koral/queue_controller.hpp"
#include "koral/smart_playlist.hpp"
#include "koral/tag_io.hpp"
#include "koral/ui_identity.hpp"
#include "koral/linux_notifications.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct LinuxPaths {
  fs::path config_dir;
  fs::path data_dir;
  fs::path cache_dir;
  bool portable = false;
};

struct DesktopEnvironmentInfo {
  std::string display_server;   /* "Wayland", "X11", or "Headless" */
  std::string desktop_name;     /* "XFCE", "KDE Plasma", "GNOME", "Trinity (TDE)", "LXQt", "MATE", etc. */
  std::string sdl_videodriver;  /* "wayland" or "x11" */
  std::string tray_protocol;    /* "StatusNotifierItem (D-Bus)", "XEmbed / AppIndicator" */
  bool mpris2_supported = true;
};

std::string to_lower_copy(std::string s) {
  for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

DesktopEnvironmentInfo detect_linux_desktop_env() {
  DesktopEnvironmentInfo info;
  const char *wayland = std::getenv("WAYLAND_DISPLAY");
  const char *display = std::getenv("DISPLAY");
  const char *xdg_de = std::getenv("XDG_CURRENT_DESKTOP");
  const char *sess_de = std::getenv("DESKTOP_SESSION");
  const char *tde_sess = std::getenv("TDE_FULL_SESSION");

  if (wayland && *wayland) {
    info.display_server = "Wayland";
    info.sdl_videodriver = "wayland";
  } else if (display && *display) {
    info.display_server = "X11";
    info.sdl_videodriver = "x11";
  } else {
    info.display_server = "Headless";
    info.sdl_videodriver = "dummy";
  }

  std::string raw_de = (xdg_de && *xdg_de) ? xdg_de : ((sess_de && *sess_de) ? sess_de : "");
  std::string low = to_lower_copy(raw_de);

  if ((tde_sess && *tde_sess) || low.find("trinity") != std::string::npos || low == "tde") {
    info.desktop_name = "Trinity (TDE)";
    info.tray_protocol = "XEmbed / TDE Systray";
  } else if (low.find("xfce") != std::string::npos) {
    info.desktop_name = "XFCE";
    info.tray_protocol = "StatusNotifier / XEmbed";
  } else if (low.find("kde") != std::string::npos || low.find("plasma") != std::string::npos) {
    info.desktop_name = "KDE Plasma";
    info.tray_protocol = "StatusNotifierItem (D-Bus)";
  } else if (low.find("gnome") != std::string::npos) {
    info.desktop_name = "GNOME";
    info.tray_protocol = "MPRIS2 / AppIndicator";
  } else if (low.find("lxqt") != std::string::npos) {
    info.desktop_name = "LXQt";
    info.tray_protocol = "StatusNotifierItem (D-Bus)";
  } else if (low.find("mate") != std::string::npos) {
    info.desktop_name = "MATE";
    info.tray_protocol = "XEmbed / AppIndicator";
  } else if (low.find("sway") != std::string::npos || low.find("hyprland") != std::string::npos) {
    info.desktop_name = raw_de;
    info.tray_protocol = "StatusNotifierItem (Wayland)";
  } else {
    info.desktop_name = raw_de.empty() ? "Generic POSIX Desktop" : raw_de;
    info.tray_protocol = "MPRIS2 / freedesktop Notifications";
  }

  return info;
}

LinuxPaths resolve_xdg_paths(const char *argv0, bool force_portable) {
  LinuxPaths p;
  if (force_portable) {
    fs::path exe_dir = fs::weakly_canonical(argv0).parent_path();
    p.config_dir = exe_dir / "portable_data" / "config";
    p.data_dir = exe_dir / "portable_data" / "data";
    p.cache_dir = exe_dir / "portable_data" / "cache";
    p.portable = true;
    return p;
  }

  const char *home = std::getenv("HOME");
  fs::path home_p = home ? fs::path(home) : fs::current_path();

  const char *xdg_cfg = std::getenv("XDG_CONFIG_HOME");
  const char *xdg_data = std::getenv("XDG_DATA_HOME");
  const char *xdg_cache = std::getenv("XDG_CACHE_HOME");

  p.config_dir = (xdg_cfg && *xdg_cfg) ? fs::path(xdg_cfg) / "koral-native"
                                       : home_p / ".config" / "koral-native";
  p.data_dir = (xdg_data && *xdg_data) ? fs::path(xdg_data) / "koral-native"
                                       : home_p / ".local" / "share" / "koral-native";
  p.cache_dir = (xdg_cache && *xdg_cache) ? fs::path(xdg_cache) / "koral-native"
                                          : home_p / ".cache" / "koral-native";
  return p;
}

std::string read_text_file(const fs::path &p) {
  std::ifstream ifs(p, std::ios::binary);
  if (!ifs) return "";
  return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

size_t scan_offline_folder(const fs::path &dir,
                           koral::LibraryStore &store,
                           koral::PlaylistCueManager &pl_mgr) {
  if (!fs::exists(dir) || !fs::is_directory(dir)) return 0;
  size_t imported = 0;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(dir, ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec || !it->is_regular_file(ec)) continue;
    std::string ext = it->path().extension().string();
    std::string lower_ext = to_lower_copy(ext);

    if (lower_ext == ".cue") {
      std::string cue_text = read_text_file(it->path());
      if (!cue_text.empty()) {
        uint64_t pid = pl_mgr.import_from_text(it->path().stem().string(),
                                               it->path().string(),
                                               cue_text,
                                               it->path().parent_path().string());
        if (const auto *pl = pl_mgr.find_playlist(pid)) {
          for (auto subtrack : pl->tracks) {
            store.add_track(std::move(subtrack));
            imported++;
          }
        }
      }
      continue;
    }

    auto codec = koral::detect_codec_from_extension(ext);
    if (codec == koral::AudioCodecFamily::Unknown) continue;

    koral::Track t;
    t.path = it->path().string();
    t.filename = it->path().filename().string();
    t.extension = ext;
    t.folder = it->path().parent_path().filename().string();
    t.title = it->path().stem().string();
    t.album = t.folder;
    t.codec = codec;
    t.file_size_bytes = it->file_size(ec);

    /* Probe header bytes for MP4/MKV/Ogg/AC4/EAC3/ALAC disambiguation */
    std::ifstream hdr_file(it->path(), std::ios::binary);
    if (hdr_file) {
      uint8_t buf[512]{};
      hdr_file.read(reinterpret_cast<char *>(buf), sizeof(buf));
      auto n = static_cast<size_t>(hdr_file.gcount());
      if (n > 0) {
        auto probe = koral::CodecRegistry::probe_magic_header({buf, n}, ext);
        if (probe.codec != koral::AudioCodecFamily::Unknown) {
          t.codec = probe.codec;
        }
      }
    }

    if (t.codec == koral::AudioCodecFamily::Wav) {
      koral::TagTools::inspect_wav_header(t.path, t);
    }
    store.add_track(std::move(t));
    imported++;
  }
  return imported;
}

} // namespace

int main(int argc, char **argv) {
  bool portable = false;
  bool software_render = false;
  bool mpris2_status = false;
  bool notify_test = false;
#ifdef KORAL_LOW_SPEC_DEFAULT
  bool low_spec = true;
#else
  bool low_spec = false;
#endif
  std::string scan_dir;
  std::string probe_path;
  std::string skin_id = "studio_dark";
  float view_w = 1280.0f;
  float view_h = 1024.0f;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--portable") {
      portable = true;
    } else if (arg == "--software-render") {
      software_render = true;
    } else if (arg == "--low-spec") {
      low_spec = true;
    } else if (arg == "--mpris2-status") {
      mpris2_status = true;
    } else if (arg == "--notify-test") {
      notify_test = true;
    } else if (arg == "--scan" && i + 1 < argc) {
      scan_dir = argv[++i];
    } else if (arg == "--probe" && i + 1 < argc) {
      probe_path = argv[++i];
    } else if (arg == "--skin" && i + 1 < argc) {
      skin_id = argv[++i];
    } else if (arg == "--viewport" && i + 1 < argc) {
      std::string vp = argv[++i];
      size_t x_pos = vp.find('x');
      if (x_pos != std::string::npos) {
        try {
          view_w = std::max(320.0f, std::stof(vp.substr(0, x_pos)));
          view_h = std::max(240.0f, std::stof(vp.substr(x_pos + 1)));
        } catch (...) {}
      }
    } else if (arg == "--help") {
      std::cout << "koral_linux (Native C++20/C17 Offline Music Box)\n"
                << "Flags:\n"
                << "  --portable          Store config/state/cache next to binary\n"
                << "  --software-render   Force CPU rendering (ideal for GT 610 / Trinity / VMs)\n"
                << "  --low-spec          Use 2s ring buffers & reduced memory footprint\n"
                << "  --skin <id>         UI identity (studio_dark, minimal_nord, compact_classic, material_touch, oled_zero)\n"
                << "  --viewport <WxH>    Test responsive layout solver (e.g. 640x480, 1280x1024)\n"
                << "  --scan <dir>        Scan a local music directory offline (including .cue)\n"
                << "  --probe <file>      Inspect codec, container, and decoder backend\n"
                << "  --mpris2-status     Print MPRIS2 D-Bus & desktop notification capabilities\n"
                << "  --notify-test       Dispatch safe test desktop notification (if daemon present)\n";
      return 0;
    }
  }

  if (!probe_path.empty()) {
    std::ifstream ifs(probe_path, std::ios::binary);
    if (!ifs) {
      std::cerr << "Cannot open file: " << probe_path << "\n";
      return 1;
    }
    std::vector<uint8_t> buf(4096);
    ifs.read(reinterpret_cast<char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
    buf.resize(static_cast<size_t>(ifs.gcount()));
    auto res = koral::CodecRegistry::probe_magic_header(buf, fs::path(probe_path).extension().string());
    std::cout << "File: " << probe_path << "\n"
              << "  Container: " << res.container_name << "\n"
              << "  Codec: " << res.codec_name << "\n"
              << "  Lossless: " << (res.lossless ? "Yes" : "No") << "\n"
              << "  Multichannel: " << (res.multichannel_capable ? "Yes (up to 7.1)" : "Stereo") << "\n"
              << "  Backend: " << koral::CodecRegistry::backend_name(res.recommended_backend) << "\n";
    return 0;
  }

  LinuxPaths paths = resolve_xdg_paths(argv[0], portable);
  std::error_code ec;
  fs::create_directories(paths.config_dir, ec);
  fs::create_directories(paths.data_dir, ec);
  fs::create_directories(paths.cache_dir, ec);

  koral::LibraryStore store;
  koral::PlaylistCueManager pl_mgr;
  fs::path state_path = paths.data_dir / "library.state";
  store.load_atomic(state_path.string());

  if (!scan_dir.empty()) {
    size_t added = scan_offline_folder(scan_dir, store, pl_mgr);
    store.save_atomic(state_path.string());
    std::cout << "Offline scan complete: " << added << " tracks imported ("
              << pl_mgr.playlists().size() << " CUE albums).\n";
  }

  phazor_perf_mode_t perf_mode = low_spec ? PHAZOR_PERF_LOW_SPEC : PHAZOR_PERF_BALANCED;
  phazor_ctx_t *audio = phazor_create_with_profile(44100, 2, PHAZOR_BACKEND_AUTO, perf_mode);
  if (!audio) {
    std::cerr << "Failed to initialize phazor_ng audio engine.\n";
    return 1;
  }

  auto desktop_env = detect_linux_desktop_env();
  auto adaptive_layout = koral::LayoutEngine::create_adaptive_layout(view_w, view_h);
  auto active_skin = koral::UiIdentityManager::preset_by_id(skin_id);
  auto emblem_shapes = koral::UiIdentityManager::emblem_primitives(active_skin.vector_emblem);
  auto notify_caps = koral::LinuxMediaNotifier::probe_environment();

  if (mpris2_status || notify_test) {
    koral::MprisTrackMetadata sample_meta;
    sample_meta.title = store.tracks().empty() ? "Fragments of Time (24-bit Master)" : store.tracks().front().title;
    sample_meta.artist = store.tracks().empty() ? "Daft Punk · Todd Edwards" : store.tracks().front().artist;
    sample_meta.album = store.tracks().empty() ? "Random Access Memories" : store.tracks().front().album;
    sample_meta.length_us = 279000000LL;
    std::cout << koral::LinuxMediaNotifier::format_mpris2_snapshot(
                     koral::MprisPlaybackStatus::Playing,
                     sample_meta,
                     false,
                     desktop_env.desktop_name)
              << "\n"
              << "  D-Bus Session Active: " << (notify_caps.mpris2_bus_available ? "Yes" : "No (Headless)") << "\n"
              << "  notify-send Binary: " << (notify_caps.freedesktop_notify_available ? notify_caps.notify_binary : "Not installed") << "\n";
    if (notify_test) {
      bool sent = koral::LinuxMediaNotifier::send_desktop_notification(sample_meta, false);
      std::cout << "  Desktop notification dispatch: " << (sent ? "Sent" : "Skipped (no active daemon)") << "\n";
    }
  }

  std::cout << "Koral Audio Linux initialized (100% offline, minimal permissions)\n"
            << "  Desktop / Display: " << desktop_env.desktop_name << " (" << desktop_env.display_server
            << ", SDL driver=" << desktop_env.sdl_videodriver << ", tray=" << desktop_env.tray_protocol << ")\n"
            << "  MPRIS2 / Notifications: " << notify_caps.bus_name
            << " (bus=" << (notify_caps.mpris2_bus_available ? "ready" : "headless")
            << ", notify-send=" << (notify_caps.freedesktop_notify_available ? "yes" : "no") << ")\n"
            << "  Data dir: " << paths.data_dir << "\n"
            << "  UI identity: " << active_skin.name << " (" << active_skin.id
            << ", emblem=" << active_skin.vector_emblem << " [" << emblem_shapes.size() << " primitives])\n"
            << "  Viewport: " << view_w << "x" << view_h
            << " (root=" << adaptive_layout.id << ", children=" << adaptive_layout.children.size() << ")\n"
            << "  Render mode: " << (software_render ? "Software (CPU)" : "Hardware (SDL3/OpenGL)") << "\n"
            << "  Performance profile: " << (low_spec ? "Low-Spec (2s ring)" : "Balanced (6s ring)") << "\n"
            << "  EQ capacity: up to " << PHAZOR_EQ_MAX_BANDS << " ISO parametric bands\n"
            << "  Supported codec families: " << koral::CodecRegistry::all_codecs().size() << "\n"
            << "  Indexed tracks: " << store.tracks().size() << "\n"
            << "  Bit-perfect diag flags: 0x" << std::hex << phazor_diagnose_bitperfect(audio) << std::dec << "\n";

  phazor_destroy(audio);
  return 0;
}
