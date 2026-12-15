#include "phazor_ng.h"
#include "koral/codec_registry.hpp"
#include "koral/cue_parser.hpp"
#include "koral/library_store.hpp"
#include "koral/playlist_cue_manager.hpp"
#include "koral/smart_playlist.hpp"
#include "koral/spectrum_fft.hpp"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

using Clock = std::chrono::steady_clock;

int main() {
  std::cout << "=== Koral Audio Low-Spec & Legacy Hardware Benchmark ===\n";

  /* 1. Memory Footprint Comparison (Balanced 6s vs Low-Spec 2s ring buffers) */
  phazor_ctx_t *bal = phazor_create_with_profile(48000, 2, PHAZOR_BACKEND_NULL_TEST, PHAZOR_PERF_BALANCED);
  phazor_ctx_t *low = phazor_create_with_profile(48000, 2, PHAZOR_BACKEND_NULL_TEST, PHAZOR_PERF_LOW_SPEC);
  size_t bal_bytes = phazor_get_ring_capacity_frames(bal) * 2 * 2 * sizeof(float);
  size_t low_bytes = phazor_get_ring_capacity_frames(low) * 2 * 2 * sizeof(float);
  std::cout << "1) Ring Buffer RAM: Balanced = " << (bal_bytes / 1024)
            << " KB, Low-Spec = " << (low_bytes / 1024) << " KB ("
            << (100 - (low_bytes * 100 / bal_bytes)) << "% reduction)\n";

  /* 2. Full DSP Chain Throughput: 60 seconds of 48kHz Stereo audio */
  phazor_eq_config_t eq{};
  eq.enabled = true;
  for (int b = 0; b < PHAZOR_EQ_BANDS; ++b) eq.band_gains_db[b] = (b % 2 == 0) ? 3.5 : -2.0;
  phazor_set_eq(low, &eq);
  phazor_bs2b_config_t bs2b{PHAZOR_BS2B_DEFAULT, 0, 0};
  phazor_set_bs2b(low, &bs2b);
  phazor_rg_config_t rg{};
  rg.mode = PHAZOR_RG_TRACK;
  rg.track_gain_db = -3.0f;
  rg.track_peak = 0.95f;
  rg.album_gain_db = -2.0f;
  rg.album_peak = 0.98f;
  rg.preamp_db = 0.0f;
  rg.fallback_gain_db = -3.0f;
  rg.target_lufs = -18.0f;
  rg.is_album_context = false;
  rg.has_track_tags = true;
  rg.prevent_clipping = true;
  rg.soft_limiter = true;
  phazor_set_replaygain(low, &rg);
  phazor_play(low);

  const size_t block_frames = 1024;
  std::vector<float> src(block_frames * 2, 0.25f);
  std::vector<float> out(block_frames * 2, 0.0f);
  const size_t total_blocks = (60 * 48000) / block_frames; /* 60s real-time audio */

  auto t0 = Clock::now();
  for (size_t i = 0; i < total_blocks; ++i) {
    phazor_push_primary_pcm(low, src.data(), block_frames);
    phazor_render_frames(low, out.data(), block_frames);
  }
  auto t1 = Clock::now();
  double dsp_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  double dsp_x = 60000.0 / dsp_ms;
  double dsp_cpu_pct = (dsp_ms / 60000.0) * 100.0;
  std::cout << std::fixed << std::setprecision(2)
            << "2) 60s Stereo DSP (RG+10-band EQ+BS2B+Limiter): " << dsp_ms << " ms ("
            << dsp_x << "x real-time, " << dsp_cpu_pct << "% of 1 core)\n";

  /* 3. 7.1 Multichannel (8ch Opus/EAC3/AC4) -> Stereo Downmix Throughput (60s @ 48kHz) */
  std::vector<float> mc8(block_frames * 8, 0.15f);
  auto t2 = Clock::now();
  for (size_t i = 0; i < total_blocks; ++i) {
    phazor_downmix_to_stereo(mc8.data(), 8, block_frames, out.data());
  }
  auto t3 = Clock::now();
  double dm_ms = std::chrono::duration<double, std::milli>(t3 - t2).count();
  std::cout << "3) 60s 8-ch (7.1) ITU-R BS.775 Downmix: " << dm_ms << " ms ("
            << (60000.0 / dm_ms) << "x real-time)\n";

  /* 4. 10,000-track Library & Smart Playlist Filter+Sort */
  koral::LibraryStore store;
  auto t4 = Clock::now();
  for (int i = 0; i < 10000; ++i) {
    koral::Track t;
    t.path = "/music/Artist_" + std::to_string(i % 200) + "/track_" + std::to_string(i) + ".flac";
    t.filename = "track_" + std::to_string(i) + ".flac";
    t.extension = ".flac";
    t.title = "Track " + std::to_string(i);
    t.artist = "Artist " + std::to_string(i % 200);
    t.album = "Album " + std::to_string(i % 500);
    t.rating = static_cast<uint8_t>((i % 10) + 1);
    t.codec = (i % 3 == 0) ? koral::AudioCodecFamily::Opus : koral::AudioCodecFamily::Flac;
    store.add_track(std::move(t));
  }
  auto spec = koral::SmartPlaylistEngine::parse_dsl(
      "Bench", "SOURCE all\nFILTER lossless\nFILTER min_rating 8\nSORT rating desc\nLIMIT 250\n");
  auto filtered = koral::SmartPlaylistEngine::evaluate(spec, store.tracks());
  auto t5 = Clock::now();
  double lib_ms = std::chrono::duration<double, std::milli>(t5 - t4).count();
  std::cout << "4) 10,000-Track Index + Smart Playlist Query (" << filtered.size()
            << " results): " << lib_ms << " ms\n";

  /* 5. CUE + M3U8 Parse & Expand */
  std::ostringstream cue_oss;
  cue_oss << "PERFORMER \"VA\"\nTITLE \"Box Set\"\nFILE \"disc.flac\" WAVE\n";
  for (int i = 1; i <= 50; ++i) {
    cue_oss << "  TRACK " << std::setw(2) << std::setfill('0') << i << " AUDIO\n"
            << "    TITLE \"Part " << i << "\"\n"
            << "    INDEX 01 " << std::setw(2) << (i * 2) << ":00:00\n";
  }
  std::string cue_str = cue_oss.str();
  koral::PlaylistCueManager mgr;
  auto t6 = Clock::now();
  for (int r = 0; r < 100; ++r) {
    mgr.import_from_text("Disc", "disc.cue", cue_str, "/music", 7200000);
  }
  auto t7 = Clock::now();
  double cue_ms = std::chrono::duration<double, std::milli>(t7 - t6).count();
  std::cout << "5) 100x 50-Track CUE Parses (5,000 subtracks): " << cue_ms << " ms\n";

  /* 6. Radix-2 FFT Low-Spec (512-pt) vs Balanced (1024-pt) */
  std::vector<float> mono(1024, 0.4f);
  auto t8 = Clock::now();
  for (int f = 0; f < 1000; ++f) {
    auto sp = koral::SpectrumAnalyzer::compute_fft(mono.data(), 512, 48000, 24);
    (void)sp;
  }
  auto t9 = Clock::now();
  double fft_ms = std::chrono::duration<double, std::milli>(t9 - t8).count();
  std::cout << "6) 1,000x 512-pt Low-Spec FFT frames: " << fft_ms << " ms ("
            << (fft_ms / 1000.0) << " ms/frame)\n";

  phazor_destroy(bal);
  phazor_destroy(low);
  return 0;
}
