#include "phazor_ng.h"
#include "koral/art_theme.hpp"
#include "koral/audio_decoder.hpp"
#include "koral/audio_output.hpp"
#include "koral/codec_registry.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <thread>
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
    std::error_code exe_ec;
    fs::path exe_path;
#ifdef __linux__
    exe_path = fs::read_symlink("/proc/self/exe", exe_ec);
    if (exe_ec || exe_path.empty()) {
      exe_ec.clear();
      exe_path = fs::weakly_canonical(argv0, exe_ec);
    }
#else
    exe_path = fs::weakly_canonical(argv0, exe_ec);
#endif
    fs::path exe_dir = exe_path.empty() ? fs::current_path(exe_ec) : exe_path.parent_path();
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

size_t scan_offline_folder(const fs::path &dir,
                           koral::LibraryStore &store,
                           koral::PlaylistCueManager &pl_mgr) {
  return store.scan_directory(dir.string(), &pl_mgr);
}

} // namespace

int main(int argc, char **argv) {
  bool portable = false;
  bool software_render = false;
  bool mpris2_status = false;
  bool notify_test = false;
  bool list_devices = false;
  int device_index = -1;
#ifdef KORAL_LOW_SPEC_DEFAULT
  bool low_spec = true;
#else
  bool low_spec = false;
#endif
  std::string scan_dir;
  std::string probe_path;
  std::string decode_check_path;
  std::string play_path;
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
    } else if (arg == "--decode-check" && i + 1 < argc) {
      decode_check_path = argv[++i];
    } else if (arg == "--list-devices") {
      list_devices = true;
    } else if (arg == "--device" && i + 1 < argc) {
      try { device_index = std::stoi(argv[++i]); } catch (...) { device_index = -1; }
    } else if (arg == "--play" && i + 1 < argc) {
      play_path = argv[++i];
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
                << "  --decode-check <f>  Decode audio file through phazor_ng (headless)\n"
                << "  --list-devices      List playback devices detected by miniaudio\n"
                << "  --play <file>       Play audio file via miniaudio + phazor_ng\n"
                << "  --device <idx>      Select playback device index for --play\n"
                << "  --mpris2-status     Print MPRIS2 D-Bus & desktop notification capabilities\n"
                << "  --notify-test       Dispatch safe test desktop notification (if daemon present)\n";
      return 0;
    }
  }

  if (list_devices) {
    std::string err;
    auto devs = koral::AudioOutputDevice::list_playback_devices(&err);
    if (devs.empty()) {
      std::cout << "No playback devices available" << (err.empty() ? "" : (": " + err)) << "\n";
      return err.empty() ? 0 : 1;
    }
    for (const auto &d : devs) {
      std::cout << "[" << d.index << "] " << d.name << (d.is_default ? " (default)" : "") << "\n";
    }
    return 0;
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

  if (!decode_check_path.empty()) {
    auto opened = koral::open_audio_decoder(decode_check_path);
    if (!opened.decoder) {
      std::cerr << "Decode failed: " << opened.error << "\n";
      return 1;
    }
    const auto &info = opened.decoder->info();
    if (info.channels > PHAZOR_MAX_CHANNELS) {
      std::cerr << "Channel count exceeds PHAZOR_MAX_CHANNELS: " << static_cast<int>(info.channels) << "\n";
      return 1;
    }
    phazor_ctx_t *ctx = phazor_create_with_profile(
        info.sample_rate, info.channels, PHAZOR_BACKEND_NULL_TEST,
        low_spec ? PHAZOR_PERF_LOW_SPEC : PHAZOR_PERF_BALANCED);
    if (!ctx) return 1;
    phazor_play(ctx);
    constexpr size_t kChunk = 1024;
    std::vector<float> in_buf(kChunk * info.channels);
    std::vector<float> out_buf(kChunk * info.channels);
    uint64_t total_frames = 0;
    float peak = 0.0f;
    double sq_sum = 0.0;
    uint64_t total_samples = 0;
    while (true) {
      const size_t got = opened.decoder->read_frames_f32(in_buf.data(), kChunk);
      if (got == 0) break;
      size_t pushed = 0;
      while (pushed < got) {
        const size_t n = phazor_push_primary_pcm(
            ctx, in_buf.data() + pushed * info.channels, got - pushed);
        pushed += n;
        if (n > 0) {
          const size_t ren = phazor_render_frames(ctx, out_buf.data(), n);
          for (size_t s = 0; s < ren * info.channels; ++s) {
            const float v = out_buf[s];
            const float a = std::fabs(v);
            if (a > peak) peak = a;
            sq_sum += static_cast<double>(v) * static_cast<double>(v);
          }
          total_samples += ren * info.channels;
          total_frames += ren;
        }
      }
    }
    phazor_destroy(ctx);
    const double rms = total_samples > 0 ? std::sqrt(sq_sum / static_cast<double>(total_samples)) : 0.0;
    std::cout << "Decode check OK: " << decode_check_path << "\n"
              << "  Codec: " << info.codec_name << "\n"
              << "  Format: " << info.sample_rate << " Hz, " << static_cast<int>(info.channels) << " ch\n"
              << "  Frames decoded & rendered: " << total_frames << "\n"
              << "  Peak: " << peak << ", RMS: " << rms << "\n";
    return 0;
  }

  if (!play_path.empty()) {
    auto opened = koral::open_audio_decoder(play_path);
    if (!opened.decoder) {
      std::cerr << "Cannot play file: " << opened.error << "\n";
      return 1;
    }
    const auto &info = opened.decoder->info();
    if (info.channels > PHAZOR_MAX_CHANNELS) {
      std::cerr << "Channel count exceeds PHAZOR_MAX_CHANNELS: " << static_cast<int>(info.channels) << "\n";
      return 1;
    }
    static std::atomic<bool> g_stop_requested{false};
    std::signal(SIGINT, [](int) { g_stop_requested.store(true, std::memory_order_relaxed); });
    phazor_ctx_t *ctx = phazor_create_with_profile(
        info.sample_rate, info.channels, PHAZOR_BACKEND_MINIAUDIO,
        low_spec ? PHAZOR_PERF_LOW_SPEC : PHAZOR_PERF_BALANCED);
    if (!ctx) return 1;
    koral::AudioOutputDevice dev;
    std::string dev_err;
    phazor_play(ctx);
    if (!dev.start(ctx, info.sample_rate, info.channels, low_spec ? 1024U : 512U, &dev_err, device_index)) {
      std::cerr << "Audio output error: " << dev_err << "\n";
      phazor_destroy(ctx);
      return 1;
    }
    std::cout << "Playing " << play_path << " (" << info.codec_name << ", "
              << info.sample_rate << " Hz, " << static_cast<int>(info.channels) << " ch)\n";
    constexpr size_t kChunk = 2048;
    std::vector<float> buf(kChunk * info.channels);
    uint64_t decoded_total = 0;
    while (!g_stop_requested.load(std::memory_order_relaxed)) {
      const size_t got = opened.decoder->read_frames_f32(buf.data(), kChunk);
      if (got == 0) break;
      size_t pushed = 0;
      while (pushed < got && !g_stop_requested.load(std::memory_order_relaxed)) {
        const size_t n = phazor_push_primary_pcm(
            ctx, buf.data() + pushed * info.channels, got - pushed);
        if (n == 0) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } else {
          pushed += n;
        }
      }
      decoded_total += pushed;
    }
    phazor_mark_primary_eos(ctx, false);
    while (!g_stop_requested.load(std::memory_order_relaxed) &&
           phazor_get_frames_rendered(ctx) < decoded_total) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    dev.stop();
    phazor_destroy(ctx);
    return 0;
  }

  LinuxPaths paths = resolve_xdg_paths(argv[0], portable);
  std::error_code ec;
  fs::create_directories(paths.config_dir, ec);
  fs::create_directories(paths.data_dir, ec);
  fs::create_directories(paths.cache_dir, ec);

  koral::LibraryStore store;
  koral::PlaylistCueManager pl_mgr(&store);
  fs::path state_path = paths.data_dir / "library.state";
  if (fs::exists(state_path, ec) && !store.load_atomic(state_path.string(), &pl_mgr)) {
    std::cerr << "Error: failed to load existing library state at " << state_path
              << "; refusing to overwrite state or backup.\n";
    return 1;
  }

  if (!scan_dir.empty()) {
    size_t added = scan_offline_folder(scan_dir, store, pl_mgr);
    store.save_atomic(state_path.string(), &pl_mgr);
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
