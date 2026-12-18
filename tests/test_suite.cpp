#undef NDEBUG
#include "phazor_ng.h"
#include "koral/art_theme.hpp"
#include "koral/cue_parser.hpp"
#include "koral/layout_engine.hpp"
#include "koral/library_store.hpp"
#include "koral/lrc_parser.hpp"
#include "koral/queue_controller.hpp"
#include "koral/smart_playlist.hpp"
#include "koral/tag_io.hpp"
#include "koral/waveform.hpp"
#include "koral/loudness_analyzer.hpp"
#include "koral/playlist_io.hpp"
#include "koral/koral_config.hpp"
#include "koral/tag_editor.hpp"
#include "koral/audio_decoder.hpp"
#include "koral/codec_registry.hpp"
#include "koral/playlist_cue_manager.hpp"
#include "koral/spectrum_fft.hpp"
#include "koral/ui_identity.hpp"
#include "koral/transition_engine.hpp"
#include "koral/offline_analytics.hpp"
#include "koral/silence_scanner.hpp"
#include "koral/linux_notifications.hpp"

#include <cassert>
#include <cstdlib>

#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << "CHECK FAILED: " << #expr << " (" << __FILE__ << ":"        \
                << __LINE__ << ")" << std::endl;                               \
      std::abort();                                                            \
    }                                                                          \
  } while (false)
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

static void test_phazor_eq_and_headroom() {
  double gains[PHAZOR_EQ_BANDS] = {6.0, 3.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 4.0, 0.0};
  double headroom = phazor_eq_compute_headroom_db(gains);
  assert(std::abs(headroom - (-6.0)) < 1e-6);

  phazor_ctx_t *ctx = phazor_create(48000, 2, PHAZOR_BACKEND_NULL_TEST);
  assert(ctx != nullptr);

  phazor_eq_config_t eq{};
  eq.enabled = true;
  for (int i = 0; i < PHAZOR_EQ_BANDS; ++i) eq.band_gains_db[i] = gains[i];
  phazor_set_eq(ctx, &eq);

  phazor_eq_config_t readback{};
  phazor_get_eq(ctx, &readback);
  assert(readback.enabled);
  assert(std::abs(readback.headroom_db - (-6.0)) < 1e-6);

  /* Render sine wave and verify finite output below clipping */
  std::vector<float> pcm(512 * 2);
  for (size_t i = 0; i < 512; ++i) {
    float v = 0.5f * std::sin(2.0f * 3.14159265f * 31.25f * static_cast<float>(i) / 48000.0f);
    pcm[i * 2 + 0] = v;
    pcm[i * 2 + 1] = v;
  }
  const size_t pushed = phazor_push_primary_pcm(ctx, pcm.data(), 512);
  CHECK(pushed == 512);
  phazor_play(ctx);
  std::vector<float> out(512 * 2, 0.0f);
  const size_t rendered = phazor_render_frames(ctx, out.data(), 512);
  CHECK(rendered == 512);

  float peaks[PHAZOR_MAX_CHANNELS]{};
  phazor_get_peak_levels(ctx, peaks);
  assert(peaks[0] > 0.05f && peaks[0] <= 1.0f);
  phazor_destroy(ctx);
}

static void test_bs2b_and_replaygain_and_bitperfect() {
  phazor_ctx_t *ctx = phazor_create(44100, 2, PHAZOR_BACKEND_PIPEWIRE);
  assert(ctx != nullptr);

  /* Bit-perfect check: clean defaults with unity volume pass bit-perfect diagnostics */
  assert(phazor_diagnose_bitperfect(ctx) == PHAZOR_BP_OK);

  /* Enable BS2B crossfeed -> hard-panned left signal bleeds subtly into right channel */
  phazor_bs2b_config_t bs2b{PHAZOR_BS2B_DEFAULT, 0, 0};
  phazor_set_bs2b(ctx, &bs2b);
  assert((phazor_diagnose_bitperfect(ctx) & PHAZOR_BP_ERR_BS2B_ENABLED) != 0);

  std::vector<float> hard_left(256 * 2, 0.0f);
  for (size_t i = 0; i < 256; ++i) hard_left[i * 2 + 0] = 0.6f;
  phazor_push_primary_pcm(ctx, hard_left.data(), 256);
  phazor_play(ctx);
  std::vector<float> out(256 * 2, 0.0f);
  phazor_render_frames(ctx, out.data(), 256);
  assert(std::abs(out[100 * 2 + 1]) > 0.01f);

  /* ReplayGain clipping prevention check */
  phazor_rg_config_t rg{};
  rg.mode = PHAZOR_RG_TRACK;
  rg.track_gain_db = 6.0f;
  rg.track_peak = 0.9f;
  rg.prevent_clipping = true;
  float eff = phazor_rg_effective_linear_gain(&rg);
  assert(eff <= (0.99f / 0.9f) + 1e-4f);

  /* Direct DSD check */
  phazor_config_t cfg{};
  phazor_get_default_config(&cfg);
  cfg.backend = PHAZOR_BACKEND_PIPEWIRE;
  cfg.allow_direct_dsd = true;
  cfg.source_format = PHAZOR_SAMPLE_DSD_U8;
  cfg.device_format = PHAZOR_SAMPLE_DSD_U8;
  phazor_set_config(ctx, &cfg);
  /* Still blocked because BS2B is on */
  assert(!phazor_can_use_direct_dsd(ctx));
  bs2b.preset = PHAZOR_BS2B_OFF;
  phazor_set_bs2b(ctx, &bs2b);
  assert(phazor_can_use_direct_dsd(ctx));

  phazor_destroy(ctx);
}

static void test_gapless_and_crossfade() {
  phazor_ctx_t *ctx = phazor_create(44100, 2, PHAZOR_BACKEND_NULL_TEST);
  phazor_config_t cfg{};
  phazor_get_default_config(&cfg);
  cfg.gapless_enabled = true;
  cfg.crossfade_ms = 0;
  phazor_set_config(ctx, &cfg);

  std::vector<float> a(100 * 2, 0.25f);
  std::vector<float> b(100 * 2, 0.50f);
  phazor_push_primary_pcm(ctx, a.data(), 100);
  phazor_push_next_pcm(ctx, b.data(), 100);
  phazor_mark_primary_eos(ctx, false);
  phazor_play(ctx);

  std::vector<float> out(150 * 2, 0.0f);
  phazor_render_frames(ctx, out.data(), 150);
  assert(std::abs(out[0] - 0.25f) < 1e-4f);
  assert(std::abs(out[120 * 2] - 0.50f) < 1e-4f);
  phazor_destroy(ctx);
}

static void test_cue_parser() {
  const std::string cue = R"(
REM GENRE Electronic
REM DATE 2024
PERFORMER "Solaris"
TITLE "Longform Disc"
FILE "album.flac" WAVE
  TRACK 01 AUDIO
    TITLE "Intro"
    INDEX 01 00:00:00
  TRACK 02 AUDIO
    TITLE "Horizon"
    PERFORMER "Guest"
    INDEX 01 03:15:37
)";
  auto sheet = koral::CueParser::parse(cue, 420000);
  assert(sheet.genre == "Electronic");
  assert(sheet.tracks.size() == 2);
  assert(sheet.tracks[0].performer == "Solaris");
  assert(sheet.tracks[1].performer == "Guest");
  assert(sheet.tracks[0].index01_ms == 0);
  assert(sheet.tracks[0].end_ms == sheet.tracks[1].index01_ms);
  assert(sheet.tracks[1].end_ms == 420000);
}

static void test_lrc_and_romaji() {
  const std::string lrc =
      "[ti:Aurora]\n"
      "[ar:Kana]\n"
      "[00:10.00]<00:10.00>Hello <00:10.50>world\n"
      "[00:15.00]Second line\n";
  auto doc = koral::LrcDocument::parse(lrc);
  assert(doc.is_word_synced);
  assert(doc.lines.size() == 2);

  auto c1 = doc.active_at(10200);
  assert(c1.line_index == 0 && c1.word_index == 0);
  auto c2 = doc.active_at(10700);
  assert(c2.line_index == 0 && c2.word_index == 1);

  doc.shift_all(500);
  assert(doc.lines[0].start_ms == 10500);
  assert(!doc.serialize().empty());

  assert(koral::LrcDocument::kana_to_romaji("さくら") == "sakura");
}

static koral::Track make_track(uint64_t id, std::string title, std::string artist,
                               std::string album, std::string genre, uint8_t rating,
                               bool loved, bool blocked, koral::AudioCodecFamily codec) {
  koral::Track t;
  t.id = id;
  t.title = std::move(title);
  t.artist = std::move(artist);
  t.album = std::move(album);
  t.genre = std::move(genre);
  t.rating = rating;
  t.loved = loved;
  t.blocked = blocked;
  t.codec = codec;
  return t;
}

static void test_smart_playlist_and_queue() {
  std::vector<koral::Track> lib;
  lib.push_back(make_track(1, "A", "Nujabes", "Modal", "Hip-Hop", 9, true, false, koral::AudioCodecFamily::Flac));
  lib.push_back(make_track(2, "B", "Nujabes", "Modal", "Hip-Hop", 6, false, false, koral::AudioCodecFamily::Mp3));
  lib.push_back(make_track(3, "C", "Daft Punk", "RAM", "Electronic", 10, true, true, koral::AudioCodecFamily::Flac));
  lib.push_back(make_track(4, "D", "Daft Punk", "RAM", "Electronic", 8, false, false, koral::AudioCodecFamily::Flac));

  auto spec = koral::SmartPlaylistEngine::parse_dsl(
      "Lossless Top",
      "SOURCE all\nFILTER lossless\nFILTER unblocked\nFILTER min_rating 8\nSORT rating desc\nLIMIT 2\n");
  auto res = koral::SmartPlaylistEngine::evaluate(spec, lib);
  assert(res.size() == 2);
  assert(res[0]->id == 1);
  assert(res[1]->id == 4);

  koral::QueueController qc(12345);
  qc.set_active_playlist({1, 2, 3, 4});
  qc.set_play_mode(koral::PlayMode::TrueShuffle);
  std::unordered_set<uint64_t> seen;
  for (int i = 0; i < 3; ++i) {
    auto next = qc.advance_next(lib);
    assert(next.has_value());
    assert(*next != 3); /* blocked track skipped */
    const bool inserted = seen.insert(*next).second;
    CHECK(inserted);
  }

  /* Forced priority queue overrides normal queue */
  qc.enqueue_normal(2);
  qc.enqueue_forced(4);
  const auto adv_forced = qc.advance_next(lib);
  CHECK(adv_forced == 4);
  const auto adv_normal = qc.advance_next(lib);
  CHECK(adv_normal == 2);
}

static void test_layout_and_art_theme() {
  auto layout = koral::LayoutEngine::create_default_desktop_layout();
  koral::LayoutEngine::solve_bounds(layout, 1440.0f, 900.0f);
  assert(layout.children.size() == 2);
  assert(layout.children[0].computed_rect.w > 300.0f);

  /* Extreme 640x480 viewport collapses sidebar cleanly rather than crushing panes */
  assert(koral::LayoutEngine::classify_viewport(640.0f, 480.0f) == koral::ViewportTier::ExtremeCompact);
  auto compact_vga = koral::LayoutEngine::create_adaptive_layout(640.0f, 480.0f);
  assert(compact_vga.children.size() == 2);
  assert(compact_vga.children[0].computed_rect.w >= 630.0f);

  std::string dumped = koral::LayoutEngine::serialize_tlayout(layout);
  auto restored = koral::LayoutEngine::deserialize_tlayout(dumped);
  assert(restored.children.size() == 2);

  std::vector<koral::Rgb> pixels = {{220, 40, 80}, {210, 45, 85}, {30, 30, 40}};
  auto pal = koral::ArtThemeEngine::extract_from_rgb(pixels, true);
  assert(pal.contrast_ratio >= 4.5);
}

static void test_library_store_and_rename() {
  koral::LibraryStore store;
  koral::Track t1;
  t1.path = "/music/a.flac"; t1.filename = "a.flac"; t1.extension = ".flac";
  t1.title = "Song"; t1.artist = "Art"; t1.album = "Alb"; t1.duration_ms = 180000;
  uint64_t id1 = store.add_track(t1);

  koral::Track t2 = t1;
  t2.path = "/music/copy/a.flac"; t2.filename = "a2.flac"; t2.duration_ms = 180500;
  store.add_track(t2);
  assert(store.detect_duplicates().size() == 1);

  uint64_t pid = store.create_playlist("Favs");
  auto *pl = store.find_playlist(pid);
  pl->track_ids = {id1, 99999}; /* 99999 is dangling */

  auto report = store.repair_and_relocate({});
  assert(report.dangling_playlist_refs_removed == 1);
  assert(pl->track_ids.size() == 1);

  fs::path tmp_state = fs::temp_directory_path() / "koral_test_state.dat";
  const bool saved_ok = store.save_atomic(tmp_state.string());
  CHECK(saved_ok);

  koral::LibraryStore loaded;
  const bool loaded_ok = loaded.load_atomic(tmp_state.string());
  CHECK(loaded_ok);
  assert(loaded.tracks().size() == 2);
  assert(loaded.playlists().size() == 1);
  fs::remove(tmp_state);

  koral::Track rt;
  rt.title = "Track: One?";
  rt.artist = "A/B";
  rt.track_number = 3;
  auto renamed = koral::TagTools::format_rename_template(rt, "%artist%/%track% - %title%");
  assert(renamed == "A_B/03 - Track_ One_");
}

static void test_waveform_and_loudness_and_fft() {
  /* 1 second 1kHz sine at 48kHz stereo */
  std::vector<float> pcm(48000 * 2);
  std::vector<float> mono(1024);
  for (size_t i = 0; i < 48000; ++i) {
    float v = 0.5f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 48000.0f);
    pcm[i * 2 + 0] = v;
    pcm[i * 2 + 1] = v;
    if (i < 1024) mono[i] = v;
  }

  auto wf = koral::WaveformGenerator::compute_rms(pcm.data(), 48000, 48000, 2, 50);
  assert(wf.rms_blocks.size() == 20);
  assert(std::abs(wf.peak - 0.5f) < 0.01f);
  assert(wf.downsample(10).size() == 10);

  auto rg = koral::LoudnessAnalyzer::analyze_track(pcm.data(), 48000, 48000, 2);
  assert(rg.integrated_lufs > -20.0f && rg.integrated_lufs < 0.0f);
  auto alb = koral::LoudnessAnalyzer::combine_album({rg, rg});
  assert(std::abs(alb.replaygain_db - rg.replaygain_db) < 0.01f);

  auto spec = koral::SpectrumAnalyzer::compute_fft(mono.data(), 1024, 48000, 32);
  assert(spec.bins.size() == 32);
  assert(spec.mid_energy > spec.treble_energy);
}

static void test_playlist_io_config_and_tag_editor() {
  const std::string m3u = "#EXTM3U\n#EXTINF:210,Track One\n/music/01.flac\n";
  auto m3u_items = koral::PlaylistIO::parse_m3u(m3u);
  assert(m3u_items.size() == 1 && m3u_items[0].duration_sec == 210);

  const std::string pls = "[playlist]\nFile1=/music/a.opus\nTitle1=Alpha\nLength1=180\n";
  auto pls_items = koral::PlaylistIO::parse_pls(pls);
  assert(pls_items.size() == 1 && pls_items[0].title == "Alpha");

  const std::string xspf = "<trackList><track><location>/m/x.mp3</location><title>X</title><duration>90000</duration></track></trackList>";
  auto xspf_items = koral::PlaylistIO::parse_xspf(xspf);
  assert(xspf_items.size() == 1 && xspf_items[0].duration_sec == 90);
  assert(!koral::PlaylistIO::export_m3u8(m3u_items).empty());

  auto cfg = koral::KoralConfig::defaults();
  assert(cfg.settings["show_bitrate"] == "true");
  assert(cfg.settings["show_sample_rate"] == "true");
  assert(cfg.settings["replaygain_mode"] == "auto");
  cfg.parse_conf("theme = Astro\ncrossfade_ms = 1200\nshow_bitrate = false\n");
  assert(cfg.settings["theme"] == "Astro");
  assert(cfg.settings["show_bitrate"] == "false");
  assert(cfg.action_for_shortcut("Space") == "play_pause");
  assert(koral::KoralConfig::builtin_themes().size() >= 8);
  assert(!koral::KoralConfig::is_safe_archive_entry_path("../../etc/passwd"));
  assert(koral::KoralConfig::is_safe_archive_entry_path("album/01.flac"));

  auto diff = koral::KoralConfig::diff_watched_folder({"b.flac", "a.flac"}, {"a.flac", "c.flac"});
  assert(diff.removed_files.size() == 1 && diff.removed_files[0] == "b.flac");
  assert(diff.added_files.size() == 1 && diff.added_files[0] == "c.flac");
  assert(diff.preserved_order_files[0] == "a.flac" && diff.preserved_order_files[1] == "c.flac");

  /* Synthetic FLAC VorbisComment block: vendor="libFLAC", 1 tag="ARTIST=Koral" */
  std::vector<uint8_t> vc = {
      7, 0, 0, 0, 'l', 'i', 'b', 'F', 'L', 'A', 'C',
      1, 0, 0, 0,
      12, 0, 0, 0, 'A', 'R', 'T', 'I', 'S', 'T', '=', 'K', 'o', 'r', 'a', 'l'
  };
  auto parsed_vc = koral::TagEditor::parse_vorbis_comment_block(vc);
  assert(parsed_vc["ARTIST"] == "Koral");

  koral::Track t;
  t.codec = koral::AudioCodecFamily::Flac;
  assert(koral::TagEditor::container_for_codec(t.codec) == koral::TagContainerFormat::VorbisComment);
  std::vector<koral::Track *> batch = {&t};
  koral::TagEditPatch patch;
  patch.genre = "Ambient";
  const size_t patched = koral::TagEditor::apply_batch_patch(batch, patch);
  CHECK(patched == 1);
  assert(t.genre == "Ambient");
}

static void test_codec_registry_and_multichannel_downmix() {
  /* Magic byte probing across containers and codecs */
  std::vector<uint8_t> ac4 = {0xAC, 0x40, 0x00, 0x10};
  auto p_ac4 = koral::CodecRegistry::probe_magic_header(ac4, "track.ac4");
  assert(p_ac4.codec == koral::AudioCodecFamily::Ac4);
  assert(p_ac4.multichannel_capable);

  std::vector<uint8_t> eac3 = {0x0B, 0x77, 0x00, 0x00, 0x00, (16 << 3)}; /* bsid = 16 -> E-AC-3 */
  auto p_eac3 = koral::CodecRegistry::probe_magic_header(eac3, "audio.ec3");
  assert(p_eac3.codec == koral::AudioCodecFamily::Eac3);

  std::vector<uint8_t> ac3 = {0x0B, 0x77, 0x00, 0x00, 0x00, (8 << 3)}; /* bsid = 8 -> AC-3 */
  auto p_ac3 = koral::CodecRegistry::probe_magic_header(ac3, "audio.ac3");
  assert(p_ac3.codec == koral::AudioCodecFamily::Ac3);

  std::vector<uint8_t> m4a_alac = {0, 0, 0, 20, 'f', 't', 'y', 'p', 'M', '4', 'A', ' ', 'a', 'l', 'a', 'c'};
  auto p_alac = koral::CodecRegistry::probe_magic_header(m4a_alac, "lossless.m4a");
  assert(p_alac.codec == koral::AudioCodecFamily::Alac);
  assert(p_alac.lossless);

  std::vector<uint8_t> mkv_opus = {0x1A, 0x45, 0xDF, 0xA3, 'A', '_', 'O', 'P', 'U', 'S'};
  auto p_mkv = koral::CodecRegistry::probe_magic_header(mkv_opus, "surround.mkv");
  assert(p_mkv.container == koral::ContainerKind::MatroskaWebm);
  assert(p_mkv.codec == koral::AudioCodecFamily::Opus);
  assert(p_mkv.multichannel_capable);

  assert(koral::CodecRegistry::is_supported_extension("audio.ac4"));
  assert(koral::CodecRegistry::is_supported_extension("movie.mkv"));
  assert(koral::CodecRegistry::is_supported_extension("track.eac3"));

  /* ITU-R BS.775 7.1 -> stereo downmix verification */
  float mc8[8] = {0.4f, 0.2f, 0.5f, 0.9f, 0.3f, 0.1f, 0.2f, 0.2f};
  float st[2]{};
  const int downmix_ok = phazor_downmix_to_stereo(mc8, 8, 1, st);
  CHECK(downmix_ok == 1);
  assert(st[0] > st[1]);
  assert(st[0] <= 1.0f && st[1] <= 1.0f);
}

static void test_playlist_cue_manager_and_low_spec() {
  /* Low-Spec ring buffer reduces capacity 3x (2s vs 6s) */
  phazor_ctx_t *bal = phazor_create_with_profile(48000, 2, PHAZOR_BACKEND_NULL_TEST, PHAZOR_PERF_BALANCED);
  phazor_ctx_t *low = phazor_create_with_profile(48000, 2, PHAZOR_BACKEND_NULL_TEST, PHAZOR_PERF_LOW_SPEC);
  assert(phazor_get_ring_capacity_frames(bal) == 48000 * 6);
  assert(phazor_get_ring_capacity_frames(low) == 48000 * 2);
  phazor_destroy(bal);
  phazor_destroy(low);

  const std::string cue = R"(
REM GENRE Synthwave
REM DATE 2025
CATALOG 0012345678901
PERFORMER "Solaris"
TITLE "Longform"
FILE "disc.wv" WAVE
  TRACK 01 AUDIO
    TITLE "Opening"
    ISRC USRC12300001
    INDEX 01 00:00:00
  TRACK 02 AUDIO
    TITLE "Finale"
    INDEX 00 02:58:00
    INDEX 01 03:00:00
)";
  koral::PlaylistCueManager mgr;
  uint64_t pid = mgr.import_from_text("Synth Mix", "disc.cue", cue, "/music/solaris", 420000);
  const auto *pl = mgr.find_playlist(pid);
  assert(pl != nullptr && pl->tracks.size() == 2);
  assert(pl->tracks[0].path == "/music/solaris/disc.wv");
  assert(pl->tracks[0].codec == koral::AudioCodecFamily::WavPack);
  assert(pl->tracks[0].end_ms == 178000); /* stops cleanly at Track 02 INDEX 00 pregap */
  assert(pl->tracks[1].start_ms == 180000);

  const bool moved_ok = mgr.move_track(pid, 0, 1);
  CHECK(moved_ok);
  assert(mgr.find_playlist(pid)->tracks[0].title == "Finale");

  /* Duplicate + deduplicate */
  koral::Track dup = mgr.find_playlist(pid)->tracks[0];
  const bool dup_added = mgr.add_track(pid, dup);
  CHECK(dup_added);
  const size_t dedup_removed = mgr.deduplicate(pid);
  CHECK(dedup_removed == 1);

  /* Export round-trip across M3U8, PLS, XSPF, and CUE */
  assert(mgr.export_playlist(pid, koral::PlaylistExportFormat::M3u8)->find("#EXTM3U") != std::string::npos);
  assert(mgr.export_playlist(pid, koral::PlaylistExportFormat::Pls)->find("NumberOfEntries=2") != std::string::npos);
  assert(mgr.export_playlist(pid, koral::PlaylistExportFormat::Xspf)->find("<playlist") != std::string::npos);
  assert(mgr.export_playlist(pid, koral::PlaylistExportFormat::Cue)->find("TRACK") != std::string::npos);
}

static void test_parametric_eq31_badges_and_ui_identities() {
  /* 31-band ISO Parametric EQ (LowShelf + Peaking + HighShelf + Stereo Width + Balance) */
  phazor_ctx_t *ctx = phazor_create(48000, 2, PHAZOR_BACKEND_NULL_TEST);
  phazor_eq_config_t eq{};
  phazor_eq_get_default_config(&eq, PHAZOR_EQ_MAX_BANDS);
  eq.enabled = true;
  eq.preamp_db = 1.5;
  eq.stereo_width = 1.25f;
  eq.balance = -0.1f;
  eq.ext_types[0] = PHAZOR_FILTER_LOW_SHELF;
  eq.ext_gains_db[0] = 4.0;
  eq.ext_q[0] = 0.707;
  eq.ext_types[30] = PHAZOR_FILTER_HIGH_SHELF;
  eq.ext_gains_db[30] = 3.0;
  phazor_set_eq(ctx, &eq);

  phazor_eq_config_t rb{};
  phazor_get_eq(ctx, &rb);
  assert(rb.active_bands == 31);
  assert(std::abs(rb.headroom_db - (-4.0)) < 1e-6);

  std::vector<float> pcm(256 * 2, 0.25f);
  phazor_push_primary_pcm(ctx, pcm.data(), 256);
  phazor_play(ctx);
  std::vector<float> out(256 * 2, 0.0f);
  const size_t rendered = phazor_render_frames(ctx, out.data(), 256);
  CHECK(rendered == 256);
  phazor_destroy(ctx);

  /* Track quality badge classification */
  koral::Track hires;
  hires.codec = koral::AudioCodecFamily::Flac;
  hires.bit_depth = 24;
  hires.sample_rate = 96000;
  assert(koral::classify_track_quality(hires).label == "HI-RES");

  koral::Track cd;
  cd.codec = koral::AudioCodecFamily::Alac;
  cd.bit_depth = 16;
  cd.sample_rate = 44100;
  assert(koral::classify_track_quality(cd).label == "CD QUALITY");

  koral::Track atmos;
  atmos.codec = koral::AudioCodecFamily::Ac4;
  atmos.channels = 8;
  atmos.sample_rate = 48000;
  assert(koral::classify_track_quality(atmos).label == "DOLBY ATMOS");

  koral::Track lossy;
  lossy.codec = koral::AudioCodecFamily::Mp3;
  lossy.bitrate_kbps = 320;
  assert(koral::classify_track_quality(lossy).label == "LOSSY");

  /* UI Identities + Cross-Platform Audio-Native Vector Emblem + .kskin round-trip */
  auto identities = koral::UiIdentityManager::builtin_identities();
  assert(identities.size() >= 7);
  auto glass = koral::UiIdentityManager::preset_by_id("liquid_glass");
  assert(glass.surface_material == "liquid_glass" && glass.glass_blur_px == 18);
  auto custom = koral::UiIdentityManager::combine_skins(
      identities[3], identities[1], identities[2], "My Custom Penryn Skin", "resonance_prism");
  custom.accent_hex = "#10b981";
  custom.surface_material = "neo_tactile";
  custom.glass_blur_px = 12;
  custom.surface_opacity = 0.82f;
  std::string dumped = koral::UiIdentityManager::serialize_kskin(custom);
  auto restored = koral::UiIdentityManager::deserialize_kskin(dumped);
  assert(restored.name == "My Custom Penryn Skin");
  assert(restored.accent_hex == "#10b981");
  assert(restored.surface_material == "neo_tactile");
  assert(restored.glass_blur_px == 12);
  assert(std::abs(restored.surface_opacity - 0.82f) < 0.02f);
  assert(restored.vector_emblem == "resonance_prism");

  auto prism_prims = koral::UiIdentityManager::emblem_primitives("resonance_prism");
  assert(prism_prims.size() == 5);
  auto wave_prims = koral::UiIdentityManager::emblem_primitives("waveform_badge");
  assert(wave_prims.size() == 6);
  auto spec_prims = koral::UiIdentityManager::emblem_primitives("spectrum_bars");
  assert(spec_prims.size() == 5);
}

static void test_extended_metadata_srlc_transitions_and_offline_analytics() {
  /* 1. Multi-artist, multi-genre, extended tags, and SRLC syllable lyrics */
  auto artists = koral::split_multi_tag_values("Daft Punk feat. Pharrell Williams; Nile Rodgers", true);
  assert(artists.size() == 3);
  assert(artists[0] == "Daft Punk" && artists[1] == "Pharrell Williams" && artists[2] == "Nile Rodgers");

  auto genres = koral::split_multi_tag_values("Electronic / Synth-Pop; Nu-Disco", false);
  assert(genres.size() == 3);

  koral::Track track;
  koral::ExtendedTags ext;
  koral::TagEditPatch patch;
  patch.title = "Fragments of Time";
  patch.artist = "Daft Punk; Todd Edwards";
  patch.genre = "Electronic; Disco";
  patch.label = "Columbia Records";
  patch.copyright = "(P) 2013 Daft Life Ltd.";
  patch.upc_barcode = "888837168625";
  patch.catalog_number = "88883716862";
  patch.isrc = "USQX91300108";
  patch.release_type = koral::ReleaseType::Album;
  patch.explicit_status = koral::ExplicitStatus::Clean;
  patch.track_number = 11;
  patch.total_tracks = 13;
  patch.disc_number = 1;
  patch.total_discs = 1;
  koral::TagEditor::apply_patch(track, ext, patch);
  assert(track.artists.size() == 2);
  assert(track.genres.size() == 2);
  assert(track.upc_barcode == "888837168625");
  assert(track.copyright == "(P) 2013 Daft Life Ltd.");
  assert(koral::release_type_to_string(track.release_type) == "Album");
  assert(koral::explicit_status_to_string(track.explicit_status) == "Clean");

  const std::string srlc_sample =
      "[ti:Fragment]\n"
      "[00:05.00]{5000,450}Driv{5450,550}ing {6000,700}down\n";
  auto srlc_doc = koral::LrcDocument::parse(srlc_sample);
  assert(srlc_doc.format == koral::LyricFormat::Srlc);
  assert(srlc_doc.lines.size() == 1);
  assert(srlc_doc.lines[0].words.size() == 3);
  assert(srlc_doc.lines[0].words[0].duration_ms == 450);
  assert(srlc_doc.serialize().find("{5000,450}") != std::string::npos);

  /* 2. Adaptive Transition Engine + Asymmetric C17 crossfade curve evaluation */
  koral::TrackTransitionHints a;
  a.track_id = 1; a.album = "Album A"; a.track_number = 1; a.duration_ms = 210000;
  a.trailing_silence_ms = 450; a.has_reverb_tail = true; a.low_energy_tail_ms = 3200;
  koral::TrackTransitionHints b;
  b.track_id = 2; b.album = "Album A"; b.track_number = 2; b.duration_ms = 240000;
  b.leading_silence_ms = 300; b.progressive_intro = true;

  koral::TransitionConfig tcfg;
  tcfg.mode = koral::TransitionMode::Intelligent;
  tcfg.respect_albums = true;
  auto album_plan = koral::AdaptiveTransitionEngine::plan_transition(a, b, tcfg);
  assert(!album_plan.should_crossfade && album_plan.use_gapless);

  b.album = "Album B";
  auto mix_plan = koral::AdaptiveTransitionEngine::plan_transition(a, b, tcfg);
  assert(mix_plan.should_crossfade && mix_plan.overlap_ms >= 3000);
  assert(mix_plan.trim_outro_silence_ms == 450);
  assert(mix_plan.single_pass_post_mix_dsp && mix_plan.zero_live_fft);

  koral::TransitionConfig fixed_low = tcfg;
  fixed_low.mode = koral::TransitionMode::Fixed;
  fixed_low.fixed_ms = 7500;
  fixed_low.low_spec_device = true;
  auto fixed_plan = koral::AdaptiveTransitionEngine::plan_transition(a, b, fixed_low);
  assert(fixed_plan.should_crossfade && fixed_plan.overlap_ms == 4000);
  assert(fixed_plan.ram_overhead_kb <= 2048);

  float g_out = 0.0f, g_in = 0.0f;
  phazor_eval_transition_gains(PHAZOR_CURVE_EXPONENTIAL, PHAZOR_CURVE_LOGARITHMIC, 0.5f, 2.0f, &g_out, &g_in);
  assert(g_out < 0.30f && g_in > 0.70f);

  /* 3. 100% Offline Listening Intelligence, Qualified Play, Recommender & Recap */
  assert(!koral::OfflineAnalyticsEngine::is_qualified_play(40000, 20000)); /* 50% of 40s < 70% */
  assert(koral::OfflineAnalyticsEngine::is_qualified_play(40000, 30000));  /* 75% of 40s >= 70% */
  assert(!koral::OfflineAnalyticsEngine::is_qualified_play(240000, 20000)); /* <30s floor */
  assert(koral::OfflineAnalyticsEngine::is_qualified_play(240000, 65000));  /* >=25% & >=30s */

  koral::OfflineAnalyticsEngine analytics;
  track.id = 1;
  koral::Track track2 = track;
  track2.id = 2; track2.title = "Horizon"; track2.artist = "Solaris"; track2.artists = {"Solaris"};
  std::vector<koral::Track> lib = {track, track2};

  analytics.record_playback_completion(1, 10, 1735689600ULL, 95000, 240000, false, 1);
  analytics.record_playback_completion(1, 10, 1735776000ULL, 110000, 240000, false, 0);
  auto stats = analytics.compute_stats(lib);
  assert(stats.qualified_plays == 2);
  assert(stats.longest_streak_days == 2);

  auto recs = analytics.recommend_offline(lib, koral::AutoplayMode::Discovery, 2);
  assert(recs.size() == 2 && recs[0].track_id == 2);

  auto recap = analytics.build_recap(lib, "Jan 2027");
  assert(recap.has_minimum_data && recap.qualified_plays == 2);

  analytics.clear_history_preserve_stats();
  assert(analytics.complete_history().empty());
  assert(analytics.compute_stats(lib).qualified_plays == 2);
}

static void test_cpp17_background_silence_scanner() {
  /* Build synthetic 48kHz stereo track: 350ms leading silence + 1000ms tone + 500ms trailing silence */
  const uint32_t sr = 48000;
  const uint8_t ch = 2;
  const size_t lead_frames = (sr * 350) / 1000;
  const size_t tone_frames = sr;
  const size_t trail_frames = (sr * 500) / 1000;
  std::vector<float> pcm((lead_frames + tone_frames + trail_frames) * ch, 0.0f);

  for (size_t i = 0; i < tone_frames; ++i) {
    float env = 0.55f;
    if (i > tone_frames - 4800) env *= static_cast<float>(tone_frames - i) / 4800.0f;
    float s = env * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
    pcm[(lead_frames + i) * 2 + 0] = s;
    pcm[(lead_frames + i) * 2 + 1] = s;
  }

  koral::LibraryStore store;
  koral::Track t;
  t.path = "/music/bg_scan_test.flac";
  t.filename = "bg_scan_test.flac";
  t.extension = ".flac";
  t.title = "Background Scan Test";
  t.duration_ms = 1850;
  uint64_t tid = store.add_track(t);

  koral::BackgroundSilenceScanner bg_scanner;
  bg_scanner.set_realtime_playback_active(true);
  bg_scanner.set_completion_callback([&store](const koral::SilenceScanResult &res) {
    store.apply_silence_scan(res.track_id,
                             res.leading_silence_ms,
                             res.trailing_silence_ms,
                             res.low_energy_tail_ms,
                             res.abrupt_ending,
                             res.progressive_intro,
                             res.has_reverb_tail,
                             res.integrated_lufs_est);
  });

  koral::SilenceScanJob job;
  job.track_id = tid;
  job.sample_rate = sr;
  job.channels = ch;
  job.custom_feeder = [&pcm](koral::SilenceStreamScanner &scanner, const std::atomic<bool> &cancel) {
    const size_t chunk = 2048;
    const size_t total_frames = pcm.size() / 2;
    for (size_t pos = 0; pos < total_frames && !cancel.load(); pos += chunk) {
      size_t n = std::min(chunk, total_frames - pos);
      scanner.feed_interleaved_f32(pcm.data() + pos * 2, n);
    }
  };
  bg_scanner.enqueue(std::move(job));
  bg_scanner.wait_idle();
  bg_scanner.stop();

  const koral::Track *scanned = store.find_track(tid);
  assert(scanned != nullptr && scanned->silence_scanned);
  assert(scanned->leading_silence_ms >= 330 && scanned->leading_silence_ms <= 370);
  assert(scanned->trailing_silence_ms >= 470 && scanned->trailing_silence_ms <= 540);

  fs::path tmp_state = fs::temp_directory_path() / "koral_silence_state.dat";
  const bool saved_sil = store.save_atomic(tmp_state.string());
  CHECK(saved_sil);
  koral::LibraryStore reloaded;
  const bool reloaded_sil = reloaded.load_atomic(tmp_state.string());
  CHECK(reloaded_sil);
  const koral::Track *reloaded_track = reloaded.find_track(tid);
  assert(reloaded_track != nullptr && reloaded_track->silence_scanned);
  assert(reloaded_track->leading_silence_ms == scanned->leading_silence_ms);
  assert(reloaded_track->trailing_silence_ms == scanned->trailing_silence_ms);
  std::error_code ec;
  fs::remove(tmp_state, ec);
}

static void test_replaygain_config_and_truepeak() {
  /* 4x true-peak + target LUFS scaling + Fallback gain + Auto album/track switching */
  std::vector<float> hot_pcm(48000 * 2);
  for (size_t i = 0; i < 48000; ++i) {
    float v = 0.85f * std::sin(2.0f * 3.14159265f * 997.0f * static_cast<float>(i) / 48000.0f);
    hot_pcm[i * 2 + 0] = v;
    hot_pcm[i * 2 + 1] = v;
  }
  koral::ReplayGainConfig rg_cfg;
  rg_cfg.target_lufs = -16.0f;
  rg_cfg.compute_true_peak_4x = true;
  auto res = koral::LoudnessAnalyzer::analyze_track(hot_pcm.data(), 48000, 48000, 2, rg_cfg);
  assert(res.true_peak >= res.sample_peak);
  assert(res.true_peak_dbtp > -3.0f);

  phazor_rg_config_t prg{};
  prg.mode = PHAZOR_RG_AUTO;
  prg.target_lufs = -14.0f;
  prg.preamp_db = 0.0f;
  prg.fallback_gain_db = -5.0f;
  prg.prevent_clipping = true;
  prg.soft_limiter = true;
  prg.is_album_context = true;
  prg.has_track_tags = true;
  prg.track_gain_db = -6.0f;
  prg.track_peak = 0.98f;
  prg.album_gain_db = -4.0f;
  prg.album_peak = 0.96f;
  /* Auto in album context selects album gain (-4 dB) + (+4 dB target shift -18->-14) = 0 dB clamped by peak */
  float eff_album = phazor_rg_effective_linear_gain(&prg);
  assert(eff_album <= (0.99f / 0.96f) + 1e-4f && eff_album > 0.5f);

  /* Fallback gain applies when track tags are missing */
  prg.has_track_tags = false;
  prg.target_lufs = -18.0f;
  float eff_fb = phazor_rg_effective_linear_gain(&prg);
  assert(std::abs(eff_fb - std::pow(10.0f, -5.0f / 20.0f)) < 1e-4f);
}

static void test_per_track_lyric_offset_and_security_bounds() {
  /* Per-track lyric offset persists independently without leaking across songs */
  koral::LibraryStore store;
  koral::Track t1;
  t1.path = "/music/song1.flac"; t1.filename = "song1.flac"; t1.extension = ".flac";
  t1.title = "Track One"; t1.duration_ms = 180000;
  koral::Track t2 = t1;
  t2.path = "/music/song2.flac"; t2.filename = "song2.flac"; t2.title = "Track Two";

  uint64_t id1 = store.add_track(t1);
  uint64_t id2 = store.add_track(t2);
  const bool lyr1_ok = store.set_track_lyric_offset(id1, -340);
  CHECK(lyr1_ok);
  const bool lyr2_ok = store.set_track_lyric_offset(id2, 620);
  CHECK(lyr2_ok);
  const bool rg_ok = store.apply_replaygain(id1, -5.4f, 0.96f, -4.8f, 0.97f);
  CHECK(rg_ok);

  fs::path state_path = fs::temp_directory_path() / "koral_rg_lyr_state.dat";
  const bool saved_rg_lyr = store.save_atomic(state_path.string());
  CHECK(saved_rg_lyr);

  koral::LibraryStore reloaded;
  const bool reloaded_rg_lyr = reloaded.load_atomic(state_path.string());
  CHECK(reloaded_rg_lyr);
  assert(reloaded.find_track(id1)->lyric_offset_ms == -340);
  assert(reloaded.find_track(id2)->lyric_offset_ms == 620);
  assert(reloaded.find_track(id1)->rg_analyzed);
  assert(std::abs(reloaded.find_track(id1)->rg_track_gain - (-5.4f)) < 1e-3f);
  std::error_code ec;
  fs::remove(state_path, ec);

  /* Malformed VorbisComment 32-bit length wraparound must not overflow or allocate */
  std::vector<uint8_t> malicious_vc = {
      0xFF, 0xFF, 0xFF, 0xFF, 'a', 'b', 'c', 'd', 0, 0, 0, 0
  };
  assert(koral::TagEditor::parse_vorbis_comment_block(malicious_vc).empty());

  /* Malformed library.state with non-numeric fields must fail gracefully without crashing */
  fs::path bad_state = fs::temp_directory_path() / "koral_bad_state.dat";
  {
    std::ofstream ofs(bad_state, std::ios::binary | std::ios::trunc);
    ofs << "KORAL_NATIVE_STATE\t1\tnot_a_number\tNaN\n"
        << "TRK\tinvalid_id\t/a\ta\t.flac\tT\tA\tB\tG\t2026\t1\t1000\t48000\t16\t2\t0\t0\t0\t0\t0\t0\tfp\n"
        << "SIL\t999\tNaN\tbad\t0\t1\t0\t0\tinf\n";
  }
  koral::LibraryStore safe_store;
  const bool loaded_bad = safe_store.load_atomic(bad_state.string());
  CHECK(loaded_bad);
  fs::remove(bad_state, ec);
}

static void test_linux_mpris2_notifications_and_extended_config() {
  /* 1. Sanitization prevents control characters or null-byte injection in desktop notifications */
  std::string dirty = "Track\nName\r\x07\tMaster";
  std::string clean = koral::LinuxMediaNotifier::sanitize_notification_text(dirty);
  assert(clean.find('\n') == std::string::npos);
  assert(clean.find('\r') == std::string::npos);
  assert(clean.find('\x07') == std::string::npos);

  koral::MprisTrackMetadata meta;
  meta.title = "Fragments of Time";
  meta.artist = "Daft Punk";
  meta.album = "Random Access Memories";
  meta.length_us = 279000000LL;
  meta.liked = true;
  meta.shuffle = true;
  meta.loop_status = koral::MprisLoopStatus::Track;

  koral::LinuxNotificationActionPrefs nprefs;
  nprefs.show_like = true;
  nprefs.show_shuffle = false;
  nprefs.show_repeat = true;
  nprefs.show_seek_10s = true;
  nprefs.action_order = {"like", "prev", "play_pause", "next", "repeat", "shuffle", "seek_fwd_10s"};

  auto argv = koral::LinuxMediaNotifier::build_notify_argv(meta, nprefs);
  assert(argv.size() >= 10);
  assert(argv[0] == "notify-send");
  bool has_like = false, has_repeat = false, has_shuffle = false, has_seek = false;
  for (const auto &arg : argv) {
    if (arg.find("--action=like:") == 0) has_like = true;
    if (arg.find("--action=repeat:Repetir (Track)") == 0) has_repeat = true;
    if (arg.find("--action=shuffle:") == 0) has_shuffle = true;
    if (arg.find("--action=seek_fwd_10s:") == 0) has_seek = true;
  }
  assert(has_like && has_repeat && !has_shuffle && has_seek);
  assert(argv[argv.size() - 2].find("Fragments of Time") != std::string::npos);

  std::string mpris_text = koral::LinuxMediaNotifier::format_mpris2_snapshot(
      koral::MprisPlaybackStatus::Playing, meta, true, "XFCE", nprefs);
  assert(mpris_text.find("org.mpris.MediaPlayer2.koral") != std::string::npos);
  assert(mpris_text.find("PlaybackStatus: Playing") != std::string::npos);
  assert(mpris_text.find("Shuffle: true") != std::string::npos);
  assert(mpris_text.find("LoopStatus: Track") != std::string::npos);
  assert(mpris_text.find("Liked: true") != std::string::npos);
  assert(mpris_text.find("A2DP/AVRCP Active") != std::string::npos);

  /* 2. KoralConfig extended defaults for Bluetooth, Lyrics blur, Shortcuts, Touch gestures, Notifications & Fonts */
  auto cfg = koral::KoralConfig::defaults();
  assert(cfg.settings.at("player_font") == "plus_jakarta");
  assert(cfg.settings.at("notif_show_like") == "true");
  assert(cfg.settings.at("notif_show_shuffle") == "true");
  assert(cfg.settings.at("notif_show_repeat") == "true");
  assert(cfg.settings.at("bt_auto_pause_disconnect") == "true");
  assert(cfg.settings.at("bt_latency_compensation_ms") == "140");
  assert(cfg.settings.at("lyrics_animation_style") == "spring_karaoke");
  assert(cfg.settings.at("lyrics_show_blur_focus") == "true");
  assert(cfg.settings.at("gesture_double_tap_center") == "play_pause");
  assert(cfg.action_for_shortcut("Space") == "play_pause");
  assert(cfg.action_for_shortcut("Alt+ArrowRight") == "next_track");
}

static void test_runtime_buffer_reconfiguration() {
  /* 1. Default buffer parameters differ cleanly between balanced and low-spec profiles */
  phazor_runtime_buffer_params_t bal{}, low{};
  phazor_get_default_buffer_params(PHAZOR_PERF_BALANCED, &bal);
  phazor_get_default_buffer_params(PHAZOR_PERF_LOW_SPEC, &low);
  assert(bal.ring_buffer_ms == 6000 && bal.audio_period_frames == 512 && bal.period_count == 3);
  assert(low.ring_buffer_ms == 2000 && low.audio_period_frames == 1024 && low.prealloc_pool_kb == 4096);

  /* 2. Runtime reconfiguration reallocates ring buffers while preserving unread PCM frames */
  phazor_ctx_t *ctx = phazor_create(48000, 2, PHAZOR_BACKEND_NULL_TEST);
  assert(ctx != nullptr);
  const size_t initial_cap = phazor_get_ring_capacity_frames(ctx);
  assert(initial_cap == 48000 * 6);

  std::vector<float> test_tone(1024 * 2);
  for (size_t i = 0; i < 1024; ++i) {
    float v = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 48000.0f);
    test_tone[i * 2 + 0] = v;
    test_tone[i * 2 + 1] = -v;
  }
  const size_t pushed_tone = phazor_push_primary_pcm(ctx, test_tone.data(), 1024);
  CHECK(pushed_tone == 1024);

  phazor_runtime_buffer_params_t custom{};
  custom.ring_buffer_ms = 8000;
  custom.audio_period_frames = 300; /* Should normalize to power of 2 -> 256 */
  custom.period_count = 4;
  custom.decode_chunk_frames = 1500; /* Should normalize to power of 2 -> 1024 */
  custom.prealloc_pool_kb = 24576;
  custom.lock_memory_mlock = false;
  custom.flush_denormals_ftz = true;
  const bool reconf_custom = phazor_reconfigure_buffers(ctx, &custom);
  CHECK(reconf_custom);

  phazor_runtime_buffer_params_t applied{};
  phazor_get_buffer_params(ctx, &applied);
  assert(applied.ring_buffer_ms == 8000);
  assert(applied.audio_period_frames == 256);
  assert(applied.period_count == 4);
  assert(applied.decode_chunk_frames == 1024);
  assert(applied.prealloc_pool_kb == 24576);
  assert(phazor_get_ring_capacity_frames(ctx) == 48000 * 8);
  assert(phazor_estimate_runtime_ram_bytes(ctx) > 24U * 1024U * 1024U);

  /* Preserved audio renders cleanly after runtime buffer expansion */
  phazor_play(ctx);
  std::vector<float> rendered(512 * 2, 0.0f);
  const size_t rendered_frames = phazor_render_frames(ctx, rendered.data(), 512);
  CHECK(rendered_frames == 512);
  float max_abs = 0.0f;
  for (float s : rendered) max_abs = std::max(max_abs, std::abs(s));
  assert(max_abs > 0.05f);
  phazor_destroy(ctx);

  /* 3. KoralConfig exposes runtime memory/buffer & POSIX/Oboe calibration keys */
  auto cfg = koral::KoralConfig::defaults();
  assert(cfg.settings.at("ring_buffer_ms") == "4000");
  assert(cfg.settings.at("audio_period_frames") == "512");
  assert(cfg.settings.at("audio_period_count") == "3");
  assert(cfg.settings.at("decode_chunk_frames") == "2048");
  assert(cfg.settings.at("memory_pool_mb") == "16");
  assert(cfg.settings.at("lock_audio_buffers") == "false");
  assert(cfg.settings.at("flush_denormals_ftz") == "true");
  assert(cfg.settings.at("posix_sched_policy") == "sched_rr");
  assert(cfg.settings.at("posix_rt_priority") == "65");
  assert(cfg.settings.at("posix_nice_level") == "-15");
  assert(cfg.settings.at("cpu_core_affinity") == "performance_cores");
  assert(cfg.settings.at("android_oboe_perf_mode") == "low_latency");
  assert(cfg.settings.at("android_oboe_sharing_mode") == "shared");
  assert(cfg.settings.at("android_mmap_burst_frames") == "128");
}

static void test_posix_rt_and_android_oboe_calibration() {
  phazor_ctx_t *ctx = phazor_create(48000, 2, PHAZOR_BACKEND_OBOE);
  assert(ctx != nullptr);

  phazor_runtime_buffer_params_t rt{};
  phazor_get_default_buffer_params(PHAZOR_PERF_BALANCED, &rt);
  rt.audio_period_frames = 256;
  rt.period_count = 2;
  rt.posix_sched_policy = PHAZOR_POSIX_FIFO;
  rt.posix_rt_priority = 120; /* Clamps safely to 99 */
  rt.posix_nice_level = -25;  /* Clamps safely to -20 */
  rt.cpu_core_affinity = PHAZOR_AFFINITY_ISOLATED;
  rt.android_oboe_perf_mode = PHAZOR_OBOE_PERF_LOW_LATENCY;
  rt.android_oboe_sharing_mode = PHAZOR_OBOE_SHARING_EXCLUSIVE;
  rt.android_mmap_burst_frames = 140; /* Snaps to 128 */
  const bool reconf_rt = phazor_reconfigure_buffers(ctx, &rt);
  CHECK(reconf_rt);

  phazor_runtime_buffer_params_t out{};
  phazor_get_buffer_params(ctx, &out);
  assert(out.posix_sched_policy == PHAZOR_POSIX_FIFO);
  assert(out.posix_rt_priority == 99);
  assert(out.posix_nice_level == -20);
  assert(out.cpu_core_affinity == PHAZOR_AFFINITY_ISOLATED);
  assert(out.android_oboe_perf_mode == PHAZOR_OBOE_PERF_LOW_LATENCY);
  assert(out.android_oboe_sharing_mode == PHAZOR_OBOE_SHARING_EXCLUSIVE);
  assert(out.android_mmap_burst_frames == 128U);

  /* Callback deadline for 256 frames @ 48 kHz = 5333 us */
  uint32_t deadline_us = phazor_estimate_callback_deadline_us(ctx);
  assert(deadline_us >= 5300U && deadline_us <= 5400U);

  /* SCHED_OTHER policy applies cleanly without CAP_SYS_NICE */
  out.posix_sched_policy = PHAZOR_POSIX_OTHER;
  const bool rt_applied = phazor_apply_posix_rt_priority(&out);
  CHECK(rt_applied);
  const bool rt_null = phazor_apply_posix_rt_priority(nullptr);
  CHECK(!rt_null);
  phazor_destroy(ctx);
}

static void test_p1_3_single_id_generator_and_cue_scan_dedup() {
  koral::LibraryStore store;
  koral::Track seed;
  seed.path = "/music/seed.flac";
  seed.filename = "seed.flac";
  seed.extension = ".flac";
  seed.title = "Seed";
  const uint64_t seed_id = store.add_track(seed);
  CHECK(seed_id == 1);

  koral::PlaylistCueManager mgr(&store);
  const std::string cue_text =
      "PERFORMER \"Artist\"\n"
      "TITLE \"Album\"\n"
      "FILE \"album.flac\" WAVE\n"
      "  TRACK 01 AUDIO\n"
      "    TITLE \"First\"\n"
      "    INDEX 01 00:00:00\n"
      "  TRACK 02 AUDIO\n"
      "    TITLE \"Second\"\n"
      "    INDEX 01 03:00:00\n";
  const uint64_t pid = mgr.import_from_text("Album", "album.cue", cue_text, "/music/album", 360000);
  const auto *pl = mgr.find_playlist(pid);
  CHECK(pl != nullptr && pl->tracks.size() == 2);
  CHECK(pl->tracks[0].id == 2 && pl->tracks[1].id == 3);

  koral::Track colliding;
  colliding.id = 1;
  colliding.path = "/music/colliding.flac";
  colliding.filename = "colliding.flac";
  colliding.extension = ".flac";
  const uint64_t reassigned = store.add_track(colliding);
  CHECK(reassigned == 4);

  const fs::path scan_dir = fs::temp_directory_path() / "koral_p1_3_scan_test";
  std::error_code ec;
  fs::remove_all(scan_dir, ec);
  fs::create_directories(scan_dir, ec);
  {
    std::ofstream f_flac(scan_dir / "00_album.flac", std::ios::binary);
    f_flac << "fLaC";
    std::ofstream f_cue(scan_dir / "zz_album.cue", std::ios::binary);
    f_cue << "PERFORMER \"Solaris\"\n"
          << "TITLE \"Disc One\"\n"
          << "FILE \"00_album.flac\" WAVE\n"
          << "  TRACK 01 AUDIO\n"
          << "    TITLE \"Opening\"\n"
          << "    INDEX 01 00:00:00\n"
          << "  TRACK 02 AUDIO\n"
          << "    TITLE \"Closing\"\n"
          << "    INDEX 01 02:30:00\n";
    std::ofstream f_mp3(scan_dir / "single.mp3", std::ios::binary);
    f_mp3 << "ID3";
  }

  koral::LibraryStore scan_store;
  koral::PlaylistCueManager scan_pl_mgr(&scan_store);
  const size_t first_count = scan_store.scan_directory(scan_dir.string(), &scan_pl_mgr);
  CHECK(first_count == 3);
  CHECK(scan_store.tracks().size() == 3);
  CHECK(scan_pl_mgr.playlists().size() == 1);

  const size_t second_count = scan_store.scan_directory(scan_dir.string(), &scan_pl_mgr);
  CHECK(second_count == 0);
  CHECK(scan_store.tracks().size() == 3);

  std::unordered_set<uint64_t> ids;
  size_t cue_count = 0;
  for (const auto &t : scan_store.tracks()) {
    const bool unique_id = ids.insert(t.id).second;
    CHECK(unique_id);
    if (t.filename == "00_album.flac") {
      CHECK(t.source == koral::SourceType::CueSubtrack);
      if (cue_count == 0) {
        CHECK(t.track_number == 1 && t.title == "Opening");
      } else {
        CHECK(t.track_number == 2 && t.title == "Closing");
      }
      ++cue_count;
    }
  }
  CHECK(cue_count == 2);

  const fs::path p13_state = scan_dir / "library.state";
  const bool p13_saved = scan_store.save_atomic(p13_state.string());
  CHECK(p13_saved);
  koral::LibraryStore reloaded_scan_store;
  const bool p13_loaded = reloaded_scan_store.load_atomic(p13_state.string());
  CHECK(p13_loaded);
  koral::PlaylistCueManager reloaded_pl_mgr(&reloaded_scan_store);
  const size_t third_count = reloaded_scan_store.scan_directory(scan_dir.string(), &reloaded_pl_mgr);
  CHECK(third_count == 0);
  CHECK(reloaded_scan_store.tracks().size() == 3);

  fs::remove_all(scan_dir, ec);
}

static void test_p1_4_50k_tracks_linear_load_and_lookup() {
  koral::LibraryStore store;
  constexpr size_t kNumTracks = 50000;
  for (size_t i = 0; i < kNumTracks; ++i) {
    koral::Track t;
    t.path = "/music/bulk/track_" + std::to_string(i) + ".flac";
    t.filename = "track_" + std::to_string(i) + ".flac";
    t.extension = ".flac";
    t.title = "Track " + std::to_string(i);
    t.duration_ms = 180000;
    const uint64_t tid = store.add_track(std::move(t));
    const bool sil_ok = store.apply_silence_scan(tid, 120, 240, 400, false, true, false, -14.0f);
    CHECK(sil_ok);
    const bool rg_ok = store.apply_replaygain(tid, -3.5f, 0.92f, -3.2f, 0.95f);
    CHECK(rg_ok);
    const bool lyr_ok = store.set_track_lyric_offset(tid, static_cast<int64_t>(i % 500) - 250);
    CHECK(lyr_ok);
  }
  CHECK(store.tracks().size() == kNumTracks);

  koral::LibraryStore mut_store;
  koral::Track a, b, c;
  a.path = "/m/a.flac"; b.path = "/m/b.flac"; c.path = "/m/c.flac";
  const uint64_t ida = mut_store.add_track(a);
  const uint64_t idb = mut_store.add_track(b);
  const uint64_t idc = mut_store.add_track(c);
  const bool removed_b = mut_store.remove_track(idb);
  CHECK(removed_b);
  CHECK(mut_store.find_track(idb) == nullptr);
  CHECK(mut_store.find_track(ida) != nullptr && mut_store.find_track(idc) != nullptr);
  const bool lyr_idc_ok = mut_store.set_track_lyric_offset(idc, 125);
  CHECK(lyr_idc_ok);
  CHECK(mut_store.find_track(idc)->lyric_offset_ms == 125);

  const fs::path state_path = fs::temp_directory_path() / "koral_p1_4_50k.dat";
  const bool saved = store.save_atomic(state_path.string());
  CHECK(saved);

  koral::LibraryStore reloaded;
  const auto t0 = std::chrono::steady_clock::now();
  const bool loaded = reloaded.load_atomic(state_path.string());
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(loaded);
  CHECK(reloaded.tracks().size() == kNumTracks);

  const auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
  std::cout << "[P1.4] Loaded 50,000 tracks (with SIL+RG+LYR) in " << elapsed_ms << " ms\n";
  CHECK(elapsed_ms < 5000);

  const koral::Track *first = reloaded.find_track(1);
  const koral::Track *last = reloaded.find_track(kNumTracks);
  CHECK(first != nullptr && first->silence_scanned && first->rg_analyzed && first->lyric_offset_ms == -250);
  CHECK(last != nullptr && last->silence_scanned && last->rg_analyzed);

  std::error_code ec;
  fs::remove(state_path, ec);
  fs::remove(state_path.string() + ".bak", ec);
}

static void test_p1_5_max_state_lines_preserves_state_and_bak() {
  const fs::path base_dir = fs::temp_directory_path() / "koral_p1_5_test";
  std::error_code ec;
  fs::remove_all(base_dir, ec);
  fs::create_directories(base_dir, ec);

  const fs::path state_path = base_dir / "library.state";
  const fs::path bak_path = base_dir / "library.state.bak";

  koral::LibraryStore store;
  koral::Track seed;
  seed.path = "/music/keep_me.flac";
  seed.filename = "keep_me.flac";
  seed.extension = ".flac";
  seed.title = "Keep Me";
  const uint64_t sid = store.add_track(seed);
  const bool lyr_ok = store.set_track_lyric_offset(sid, 321);
  CHECK(lyr_ok);

  const bool saved1 = store.save_atomic(state_path.string());
  CHECK(saved1);
  const bool saved2 = store.save_atomic(state_path.string());
  CHECK(saved2);
  CHECK(fs::exists(bak_path, ec));
  const auto bak_size_before = fs::file_size(bak_path, ec);

  {
    std::ofstream ofs(state_path, std::ios::binary | std::ios::trunc);
    ofs << "KORAL_NATIVE_STATE\t1\t2\t1\n";
    for (size_t i = 1; i < 500005; ++i) {
      ofs << "# filler line " << i << "\n";
    }
  }

  const bool loaded_oversized = store.load_atomic(state_path.string());
  CHECK(!loaded_oversized);

  CHECK(store.tracks().size() == 1);
  const koral::Track *kept = store.find_track(sid);
  CHECK(kept != nullptr && kept->title == "Keep Me" && kept->lyric_offset_ms == 321);
  CHECK(fs::exists(bak_path, ec));
  CHECK(fs::file_size(bak_path, ec) == bak_size_before);

  koral::LibraryStore recovered;
  const bool loaded_bak = recovered.load_atomic(bak_path.string());
  CHECK(loaded_bak);
  CHECK(recovered.tracks().size() == 1);
  CHECK(recovered.find_track(sid) != nullptr && recovered.find_track(sid)->lyric_offset_ms == 321);

  fs::remove_all(base_dir, ec);
}

static void test_p2_4_save_atomic_posix_fsync_and_cleanup() {
  const fs::path base_dir = fs::temp_directory_path() / "koral_p2_4_test";
  std::error_code ec;
  fs::remove_all(base_dir, ec);
  fs::create_directories(base_dir, ec);

  const fs::path state_path = base_dir / "library.state";
  const fs::path tmp_path = base_dir / "library.state.tmp";
  const fs::path bak_path = base_dir / "library.state.bak";

  koral::LibraryStore store;
  koral::Track t;
  t.path = "/music/fsync_test.flac";
  t.filename = "fsync_test.flac";
  t.extension = ".flac";
  t.title = "Fsync Track";
  const uint64_t id = store.add_track(t);
  const bool lyr_ok = store.set_track_lyric_offset(id, -150);
  CHECK(lyr_ok);

  const bool s1 = store.save_atomic(state_path.string());
  CHECK(s1);
  CHECK(fs::exists(state_path, ec));
  CHECK(!fs::exists(tmp_path, ec));

  t.path = "/music/fsync_test_2.flac";
  t.filename = "fsync_test_2.flac";
  t.title = "Fsync Track 2";
  store.add_track(t);
  const bool s2 = store.save_atomic(state_path.string());
  CHECK(s2);
  CHECK(fs::exists(state_path, ec));
  CHECK(fs::exists(bak_path, ec));
  CHECK(!fs::exists(tmp_path, ec));

  koral::LibraryStore reloaded;
  const bool l_ok = reloaded.load_atomic(state_path.string());
  CHECK(l_ok);
  CHECK(reloaded.tracks().size() == 2);
  CHECK(reloaded.find_track(id) != nullptr && reloaded.find_track(id)->lyric_offset_ms == -150);

  const fs::path bad_target = base_dir / "missing_subdir" / "library.state";
  const bool bad_save = store.save_atomic(bad_target.string());
  CHECK(!bad_save);

  fs::remove_all(base_dir, ec);
}

static void test_p1_1_reconfigure_guard_and_ring_capacity() {
  phazor_ctx_t *ctx = phazor_create_with_profile(8000, 2, PHAZOR_BACKEND_NULL_TEST, PHAZOR_PERF_LOW_SPEC);
  CHECK(ctx != nullptr);
  const size_t cap = phazor_get_ring_capacity_frames(ctx);
  CHECK(cap == 8000 * 2);

  /* Fill exact usable capacity and verify extra frame is rejected */
  std::vector<float> full(cap * 2, 0.25f);
  std::vector<float> one(2, 0.5f);
  const size_t pushed_full = phazor_push_primary_pcm(ctx, full.data(), cap);
  CHECK(pushed_full == cap);
  const size_t pushed_extra = phazor_push_primary_pcm(ctx, one.data(), 1);
  CHECK(pushed_extra == 0);

  /* Drain half and push half to verify sentinel-slot wraparound */
  std::vector<float> half(cap, 0.0f);
  phazor_play(ctx);
  const size_t rendered_half = phazor_render_frames(ctx, half.data(), cap / 2);
  CHECK(rendered_half == cap / 2);

  /* Reconfiguration must be rejected while PLAYING */
  phazor_runtime_buffer_params_t params{};
  phazor_get_default_buffer_params(PHAZOR_PERF_BALANCED, &params);
  params.ring_buffer_ms = 3000;
  CHECK(!phazor_reconfigure_buffers(ctx, &params));

  /* Reconfiguration must also be rejected while PAUSED */
  phazor_pause(ctx, false);
  CHECK(phazor_get_state(ctx) == PHAZOR_STATE_PAUSED);
  CHECK(!phazor_reconfigure_buffers(ctx, &params));

  /* Push across wraparound while paused, then verify stop allows reconfigure */
  const size_t pushed_wrap = phazor_push_primary_pcm(ctx, full.data(), cap / 2);
  CHECK(pushed_wrap == cap / 2);
  const size_t pushed_wrap_extra = phazor_push_primary_pcm(ctx, one.data(), 1);
  CHECK(pushed_wrap_extra == 0);

  phazor_stop(ctx, false);
  CHECK(phazor_get_state(ctx) == PHAZOR_STATE_STOPPED);
  CHECK(phazor_reconfigure_buffers(ctx, &params));
  CHECK(phazor_get_ring_capacity_frames(ctx) == 8000 * 3);

  phazor_destroy(ctx);
}

static void test_p3_1_p3_2_true_peak_fir_and_k_weighting() {
  /* P3.1 / H1: fs/4 sine at phase pi/4 has sample_peak = 0.707107 and inter-sample true_peak ~ 1.0 */
  const double kPi = 3.14159265358979323846;
  const size_t n_h1 = 480;
  std::vector<float> h1_pcm(n_h1 * 2, 0.0f);
  for (size_t i = 0; i < n_h1; ++i) {
    float v = static_cast<float>(std::sin(2.0 * kPi * 0.25 * static_cast<double>(i) + kPi / 4.0));
    h1_pcm[i * 2 + 0] = v;
    h1_pcm[i * 2 + 1] = v;
  }
  koral::ReplayGainConfig tp_cfg;
  tp_cfg.compute_true_peak_4x = true;
  auto h1_res = koral::LoudnessAnalyzer::analyze_track(h1_pcm.data(), n_h1, 48000, 2, tp_cfg);
  std::cout << "[P3.1] H1 fs/4 pi/4: sample_peak=" << h1_res.sample_peak
            << " true_peak=" << h1_res.true_peak
            << " dBTP=" << h1_res.true_peak_dbtp << "\n";
  CHECK(std::abs(h1_res.sample_peak - 0.707107f) < 0.002f);
  CHECK(h1_res.true_peak >= 0.98f && h1_res.true_peak <= 1.05f);
  CHECK(h1_res.true_peak_dbtp >= -0.2f && h1_res.true_peak_dbtp <= 0.45f);

  /* P3.2 / H2: ITU-R BS.1770-4 K-weighting at 48 kHz */
  auto make_stereo_sine = [&](double freq_hz, uint32_t sr, size_t frames) {
    std::vector<float> pcm(frames * 2, 0.0f);
    for (size_t i = 0; i < frames; ++i) {
      float v = static_cast<float>(std::sin(2.0 * kPi * freq_hz * static_cast<double>(i) / static_cast<double>(sr)));
      pcm[i * 2 + 0] = v;
      pcm[i * 2 + 1] = v;
    }
    return pcm;
  };
  auto pcm_100 = make_stereo_sine(100.0, 48000, 48000);
  auto pcm_997 = make_stereo_sine(997.0, 48000, 48000);
  auto pcm_4k = make_stereo_sine(4000.0, 48000, 48000);
  auto r100 = koral::LoudnessAnalyzer::analyze_track(pcm_100.data(), 48000, 48000, 2, tp_cfg);
  auto r997 = koral::LoudnessAnalyzer::analyze_track(pcm_997.data(), 48000, 48000, 2, tp_cfg);
  auto r4k = koral::LoudnessAnalyzer::analyze_track(pcm_4k.data(), 48000, 48000, 2, tp_cfg);
  std::cout << "[P3.2] 48kHz LUFS: 100Hz=" << r100.integrated_lufs
            << " 997Hz=" << r997.integrated_lufs
            << " 4kHz=" << r4k.integrated_lufs << "\n";
  /* 997 Hz stereo amp=1.0 should read ~0.00 LUFS under BS.1770-4 K-weighting */
  CHECK(std::abs(r997.integrated_lufs - 0.0f) < 0.2f);
  /* K-weighting attenuates 100 Hz relative to 997 Hz (~-1.82 dB) and boosts 4 kHz (~+3.28 dB) */
  CHECK((r997.integrated_lufs - r100.integrated_lufs) > 1.2f);
  CHECK((r4k.integrated_lufs - r997.integrated_lufs) > 2.5f);

  /* Analytical K-weighting path at 44.1 kHz */
  auto pcm_997_44k = make_stereo_sine(997.0, 44100, 44100);
  auto r997_44k = koral::LoudnessAnalyzer::analyze_track(pcm_997_44k.data(), 44100, 44100, 2, tp_cfg);
  CHECK(std::abs(r997_44k.integrated_lufs - 0.0f) < 0.25f);
}

static void test_p3_3_p3_4_curves_and_dsp_response() {
  /* P3.3: Default transition curve is EQUAL_POWER and preserves energy */
  phazor_config_t cfg{};
  phazor_get_default_config(&cfg);
  CHECK(cfg.crossfade_out_curve == PHAZOR_CURVE_EQUAL_POWER);
  CHECK(cfg.crossfade_in_curve == PHAZOR_CURVE_EQUAL_POWER);
  for (int i = 0; i <= 4; ++i) {
    float t = static_cast<float>(i) * 0.25f;
    float g_out = 0.0f, g_in = 0.0f;
    phazor_eval_transition_gains(cfg.crossfade_out_curve, cfg.crossfade_in_curve, t, 2.0f, &g_out, &g_in);
    CHECK(std::abs(g_out * g_out + g_in * g_in - 1.0f) < 1e-4f);
  }

  /* P3.4: Measure steady-state RMS response of Shelf / LP / HP biquads and BS2B crossfeed */
  auto measure_eq_rms = [](phazor_filter_type_t type, double cutoff_hz, double gain_db, double tone_hz) {
    const uint32_t sr = 48000;
    const size_t frames = 4096;
    phazor_ctx_t *ctx = phazor_create(sr, 2, PHAZOR_BACKEND_NULL_TEST);
    CHECK(ctx != nullptr);
    phazor_eq_config_t eq{};
    phazor_eq_get_default_config(&eq, 10);
    eq.enabled = true;
    eq.auto_headroom = false;
    eq.active_bands = 15;
    for (int b = 0; b < PHAZOR_EQ_MAX_BANDS; ++b) {
      eq.ext_gains_db[b] = 0.0;
      eq.ext_q[b] = 0.7071;
      eq.ext_types[b] = PHAZOR_FILTER_PEAKING;
    }
    eq.ext_types[0] = type;
    eq.ext_freqs_hz[0] = cutoff_hz;
    eq.ext_gains_db[0] = gain_db;
    eq.ext_q[0] = 0.7071;
    phazor_set_eq(ctx, &eq);

    std::vector<float> in(frames * 2), out(frames * 2);
    const double kPi = 3.14159265358979323846;
    for (size_t i = 0; i < frames; ++i) {
      float v = 0.25f * static_cast<float>(std::sin(2.0 * kPi * tone_hz * static_cast<double>(i) / static_cast<double>(sr)));
      in[i * 2 + 0] = v;
      in[i * 2 + 1] = v;
    }
    CHECK(phazor_push_primary_pcm(ctx, in.data(), frames) == frames);
    phazor_play(ctx);
    CHECK(phazor_render_frames(ctx, out.data(), frames) == frames);
    phazor_destroy(ctx);

    double sq = 0.0;
    const size_t start = frames / 2;
    for (size_t i = start; i < frames; ++i) {
      double s = out[i * 2];
      sq += s * s;
    }
    return std::sqrt(sq / static_cast<double>(frames - start));
  };

  /* Low shelf +6 dB @ 150 Hz boosts 60 Hz relative to 4 kHz */
  const double ls_low = measure_eq_rms(PHAZOR_FILTER_LOW_SHELF, 150.0, 6.0, 60.0);
  const double ls_high = measure_eq_rms(PHAZOR_FILTER_LOW_SHELF, 150.0, 6.0, 4000.0);
  CHECK(ls_low > ls_high * 1.6);

  /* High shelf +6 dB @ 4 kHz boosts 8 kHz relative to 100 Hz */
  const double hs_low = measure_eq_rms(PHAZOR_FILTER_HIGH_SHELF, 4000.0, 6.0, 100.0);
  const double hs_high = measure_eq_rms(PHAZOR_FILTER_HIGH_SHELF, 4000.0, 6.0, 8000.0);
  CHECK(hs_high > hs_low * 1.5);

  /* Low-pass @ 1 kHz attenuates 8 kHz relative to 200 Hz */
  const double lp_low = measure_eq_rms(PHAZOR_FILTER_LOW_PASS, 1000.0, 0.0, 200.0);
  const double lp_high = measure_eq_rms(PHAZOR_FILTER_LOW_PASS, 1000.0, 0.0, 8000.0);
  CHECK(lp_low > lp_high * 10.0);

  /* High-pass @ 1 kHz attenuates 100 Hz relative to 4 kHz */
  const double hp_low = measure_eq_rms(PHAZOR_FILTER_HIGH_PASS, 1000.0, 0.0, 100.0);
  const double hp_high = measure_eq_rms(PHAZOR_FILTER_HIGH_PASS, 1000.0, 0.0, 4000.0);
  CHECK(hp_high > hp_low * 10.0);

  /* BS2B crossfeed feeds a hard-left 500 Hz tone into the right channel */
  phazor_ctx_t *bs_ctx = phazor_create(48000, 2, PHAZOR_BACKEND_NULL_TEST);
  CHECK(bs_ctx != nullptr);
  phazor_bs2b_config_t bs2b{PHAZOR_BS2B_DEFAULT, 0, 0};
  phazor_set_bs2b(bs_ctx, &bs2b);
  std::vector<float> left_only(2048 * 2, 0.0f), bs_out(2048 * 2, 0.0f);
  const double kPi = 3.14159265358979323846;
  for (size_t i = 0; i < 2048; ++i) {
    left_only[i * 2 + 0] = 0.5f * static_cast<float>(std::sin(2.0 * kPi * 500.0 * static_cast<double>(i) / 48000.0));
  }
  CHECK(phazor_push_primary_pcm(bs_ctx, left_only.data(), 2048) == 2048);
  phazor_play(bs_ctx);
  CHECK(phazor_render_frames(bs_ctx, bs_out.data(), 2048) == 2048);
  phazor_destroy(bs_ctx);
  double r_sq = 0.0, l_sq = 0.0;
  for (size_t i = 1024; i < 2048; ++i) {
    l_sq += bs_out[i * 2 + 0] * bs_out[i * 2 + 0];
    r_sq += bs_out[i * 2 + 1] * bs_out[i * 2 + 1];
  }
  CHECK(r_sq > 1e-4 && l_sq > r_sq);
}

static void test_p2_3_cue_playlist_persistence() {
  namespace fs = std::filesystem;
  const fs::path base_dir = fs::temp_directory_path() / "koral_p2_3_test";
  std::error_code ec;
  fs::remove_all(base_dir, ec);
  fs::create_directories(base_dir, ec);
  const fs::path state_path = base_dir / "library.state";

  koral::LibraryStore store;
  koral::PlaylistCueManager pl_mgr(&store);
  const std::string cue_text =
      "PERFORMER \"Test Artist\"\n"
      "TITLE \"Test Album\"\n"
      "FILE \"album.flac\" WAVE\n"
      "  TRACK 01 AUDIO\n"
      "    TITLE \"Opening\"\n"
      "    INDEX 01 00:00:00\n"
      "  TRACK 02 AUDIO\n"
      "    TITLE \"Finale\"\n"
      "    INDEX 01 03:30:00\n";
  const uint64_t pid = pl_mgr.import_from_text("Cue Album", "album.cue", cue_text, "/music");
  CHECK(pid > 0);
  const auto *orig_pl = pl_mgr.find_playlist(pid);
  CHECK(orig_pl != nullptr && orig_pl->tracks.size() == 2);
  CHECK(store.save_atomic(state_path.string(), &pl_mgr));

  /* Reload into fresh store + manager and verify CUE subtracks survive */
  koral::LibraryStore reloaded_store;
  koral::PlaylistCueManager reloaded_mgr(&reloaded_store);
  CHECK(reloaded_store.load_atomic(state_path.string(), &reloaded_mgr));
  CHECK(reloaded_mgr.playlists().size() == 1);
  const auto *rpl = reloaded_mgr.find_playlist(pid);
  CHECK(rpl != nullptr && rpl->name == "Cue Album" && rpl->tracks.size() == 2);
  CHECK(rpl->tracks[0].title == "Opening" && rpl->tracks[0].source == koral::SourceType::CueSubtrack);
  CHECK(rpl->tracks[1].title == "Finale" && rpl->tracks[1].start_ms == 210000);
  CHECK(rpl->tracks[0].end_ms == 210000);

  /* Verify next_playlist_id_ advances beyond restored id */
  const uint64_t pid2 = reloaded_mgr.create_playlist("Second");
  CHECK(pid2 > pid);

  /* Verify failed load (kMaxStateLines) preserves existing pl_mgr playlists */
  const fs::path bad_state = base_dir / "bad.state";
  {
    std::ofstream ofs(bad_state, std::ios::binary | std::ios::trunc);
    ofs << "KORAL_NATIVE_STATE\t1\t1\t1\n";
    for (int i = 0; i < 500005; ++i) ofs << "BAD\n";
  }
  CHECK(!reloaded_store.load_atomic(bad_state.string(), &reloaded_mgr));
  CHECK(reloaded_mgr.playlists().size() == 2);

  fs::remove_all(base_dir, ec);
}

static void test_p0_1_audio_decoder_wav_and_unsupported() {
  namespace fs = std::filesystem;
  const fs::path base_dir = fs::temp_directory_path() / "koral_p0_1_test";
  std::error_code ec;
  fs::remove_all(base_dir, ec);
  fs::create_directories(base_dir, ec);
  const fs::path wav_path = base_dir / "tone.wav";

  /* Synthesize a valid 48 kHz 16-bit PCM stereo WAV (0.5 s = 24,000 frames, 440 Hz @ 0.5 amp) */
  const uint32_t sr = 48000;
  const uint16_t ch = 2;
  const uint16_t bps = 16;
  const uint32_t frames = 24000;
  const uint32_t data_bytes = frames * ch * (bps / 8);
  const uint32_t riff_size = 36 + data_bytes;
  const uint32_t byte_rate = sr * ch * (bps / 8);
  const uint16_t block_align = ch * (bps / 8);
  {
    std::ofstream ofs(wav_path, std::ios::binary | std::ios::trunc);
    CHECK(ofs.is_open());
    auto write_u32 = [&](uint32_t v) {
      const char b[4] = {
          static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
          static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF)};
      ofs.write(b, 4);
    };
    auto write_u16 = [&](uint16_t v) {
      const char b[2] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF)};
      ofs.write(b, 2);
    };
    ofs.write("RIFF", 4);
    write_u32(riff_size);
    ofs.write("WAVEfmt ", 8);
    write_u32(16);
    write_u16(1); /* PCM */
    write_u16(ch);
    write_u32(sr);
    write_u32(byte_rate);
    write_u16(block_align);
    write_u16(bps);
    ofs.write("data", 4);
    write_u32(data_bytes);
    const double kPi = 3.14159265358979323846;
    for (uint32_t i = 0; i < frames; ++i) {
      const double s = 0.5 * std::sin(2.0 * kPi * 440.0 * static_cast<double>(i) / static_cast<double>(sr));
      const int16_t pcm = static_cast<int16_t>(s * 32767.0);
      write_u16(static_cast<uint16_t>(pcm));
      write_u16(static_cast<uint16_t>(pcm));
    }
  }

  CHECK(koral::is_decoder_extension_supported(".wav"));
  CHECK(koral::is_decoder_extension_supported(".flac"));
  CHECK(koral::is_decoder_extension_supported(".mp3"));
  CHECK(koral::is_decoder_extension_supported(".ogg"));
  CHECK(!koral::is_decoder_extension_supported(".m4a"));
  CHECK(!koral::is_decoder_extension_supported(".aac"));

  auto opened = koral::open_audio_decoder(wav_path.string());
  CHECK(opened.decoder != nullptr && opened.decoder->is_open());
  CHECK(opened.decoder->info().sample_rate == 48000);
  CHECK(opened.decoder->info().channels == 2);
  CHECK(opened.decoder->info().total_frames == frames);

  /* Stream decoded PCM through phazor_ng */
  phazor_ctx_t *ctx = phazor_create(48000, 2, PHAZOR_BACKEND_NULL_TEST);
  CHECK(ctx != nullptr);
  phazor_play(ctx);
  std::vector<float> in_buf(512 * 2), out_buf(512 * 2);
  uint64_t total_dec = 0;
  float peak = 0.0f;
  while (true) {
    const size_t got = opened.decoder->read_frames_f32(in_buf.data(), 512);
    if (got == 0) break;
    CHECK(phazor_push_primary_pcm(ctx, in_buf.data(), got) == got);
    CHECK(phazor_render_frames(ctx, out_buf.data(), got) == got);
    for (size_t s = 0; s < got * 2; ++s) {
      peak = std::max(peak, std::fabs(out_buf[s]));
    }
    total_dec += got;
  }
  CHECK(total_dec == frames);
  CHECK(std::abs(peak - 0.5f) < 0.01f);
  phazor_destroy(ctx);

  /* Verify seek_frame works cleanly */
  CHECK(opened.decoder->seek_frame(12000));
  const size_t after_seek = opened.decoder->read_frames_f32(in_buf.data(), 512);
  CHECK(after_seek == 512);

  /* Decision §8.1: M4A/AAC explicitly rejected with clear message */
  auto m4a = koral::open_audio_decoder("track.m4a");
  CHECK(m4a.decoder == nullptr);
  CHECK(m4a.error.find("AAC/M4A") != std::string::npos);

  fs::remove_all(base_dir, ec);
}

int main() {
  test_phazor_eq_and_headroom();
  test_bs2b_and_replaygain_and_bitperfect();
  test_gapless_and_crossfade();
  test_cue_parser();
  test_lrc_and_romaji();
  test_smart_playlist_and_queue();
  test_layout_and_art_theme();
  test_library_store_and_rename();
  test_waveform_and_loudness_and_fft();
  test_playlist_io_config_and_tag_editor();
  test_codec_registry_and_multichannel_downmix();
  test_playlist_cue_manager_and_low_spec();
  test_parametric_eq31_badges_and_ui_identities();
  test_extended_metadata_srlc_transitions_and_offline_analytics();
  test_cpp17_background_silence_scanner();
  test_replaygain_config_and_truepeak();
  test_per_track_lyric_offset_and_security_bounds();
  test_linux_mpris2_notifications_and_extended_config();
  test_runtime_buffer_reconfiguration();
  test_posix_rt_and_android_oboe_calibration();
  test_p1_3_single_id_generator_and_cue_scan_dedup();
  test_p1_4_50k_tracks_linear_load_and_lookup();
  test_p1_5_max_state_lines_preserves_state_and_bak();
  test_p2_4_save_atomic_posix_fsync_and_cleanup();
  test_p1_1_reconfigure_guard_and_ring_capacity();
  test_p3_1_p3_2_true_peak_fir_and_k_weighting();
  test_p3_3_p3_4_curves_and_dsp_response();
  test_p2_3_cue_playlist_persistence();
  test_p0_1_audio_decoder_wav_and_unsupported();
  std::cout << "ALL 29 NATIVE C++20/C++17/C17 TEST SUITES PASSED\n";
  return 0;
}

