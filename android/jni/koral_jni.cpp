#include "phazor_ng.h"
#include "koral/audio_decoder.hpp"
#include "koral/audio_output.hpp"
#include "koral/codec_registry.hpp"
#include "koral/layout_engine.hpp"
#include "koral/library_store.hpp"
#include "koral/lrc_parser.hpp"
#include "koral/playlist_cue_manager.hpp"
#include "koral/queue_controller.hpp"
#include "koral/smart_playlist.hpp"
#include "koral/ui_identity.hpp"
#include "koral/silence_scanner.hpp"

#include <jni.h>
#include <memory>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct AndroidRuntime {
  AndroidRuntime() : playlist_mgr(&store) {}
  std::mutex mu;
  phazor_ctx_t *audio = nullptr;
  std::atomic<phazor_ctx_t *> audio_snapshot{nullptr};
  std::atomic<uint32_t> active_renders{0};
  koral::AudioOutputDevice output_device;
  std::unique_ptr<koral::AudioDecoder> decoder;
  std::thread decode_thread;
  std::atomic<bool> decode_stop{false};
  std::atomic<int64_t> pending_seek_frame{-1};
  std::atomic<bool> playing_flag{false};
  phazor_perf_mode_t perf_mode = PHAZOR_PERF_BALANCED;
  koral::LibraryStore store;
  koral::PlaylistCueManager playlist_mgr;
  koral::QueueController queue;
  std::string state_path;
};

void stop_playback_locked(AndroidRuntime &rt) {
  rt.decode_stop.store(true, std::memory_order_release);
  if (rt.decode_thread.joinable()) {
    rt.decode_thread.join();
  }
  rt.output_device.stop();
  rt.decoder.reset();
  rt.playing_flag.store(false, std::memory_order_release);
  rt.pending_seek_frame.store(-1, std::memory_order_release);
  if (rt.audio) {
    phazor_stop(rt.audio, false);
  }
}

void destroy_audio_locked(AndroidRuntime &rt) {
  if (!rt.audio) return;
  rt.audio_snapshot.store(nullptr, std::memory_order_seq_cst);
  while (rt.active_renders.load(std::memory_order_seq_cst) != 0) {
    std::this_thread::yield();
  }
  phazor_destroy(rt.audio);
  rt.audio = nullptr;
}

AndroidRuntime &runtime() {
  static AndroidRuntime rt;
  return rt;
}

} // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeInitWithProfile(
    JNIEnv *env, jobject, jstring stateDir, jint sampleRate, jboolean lowSpec) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);

  if (!stateDir) return JNI_FALSE;
  const char *c_dir = env->GetStringUTFChars(stateDir, nullptr);
  if (!c_dir) return JNI_FALSE;
  rt.state_path = std::string(c_dir) + "/library.state";
  env->ReleaseStringUTFChars(stateDir, c_dir);

  stop_playback_locked(rt);
  destroy_audio_locked(rt);
  uint32_t safe_sr = (sampleRate >= 8000 && sampleRate <= 384000) ? static_cast<uint32_t>(sampleRate) : 48000;
  phazor_perf_mode_t mode = (lowSpec == JNI_TRUE) ? PHAZOR_PERF_LOW_SPEC : PHAZOR_PERF_BALANCED;
  rt.perf_mode = mode;
  rt.audio = phazor_create_with_profile(
      safe_sr,
      2,
      PHAZOR_BACKEND_MINIAUDIO,
      mode);
  rt.audio_snapshot.store(rt.audio, std::memory_order_release);
  rt.store.load_atomic(rt.state_path, &rt.playlist_mgr);
  return rt.audio != nullptr ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeInit(JNIEnv *env, jobject thiz, jstring stateDir, jint sampleRate) {
  return Java_com_koral_audioplayer_NativeBridge_nativeInitWithProfile(env, thiz, stateDir, sampleRate, JNI_FALSE);
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeShutdown(JNIEnv *, jobject) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.state_path.empty()) {
    rt.store.save_atomic(rt.state_path, &rt.playlist_mgr);
  }
  stop_playback_locked(rt);
  destroy_audio_locked(rt);
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSetEqBand(JNIEnv *, jobject, jint band, jdouble gainDb, jboolean enabled) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.audio || band < 0 || band >= PHAZOR_EQ_BANDS) return;
  phazor_eq_config_t eq{};
  phazor_get_eq(rt.audio, &eq);
  eq.enabled = (enabled == JNI_TRUE);
  eq.band_gains_db[band] = gainDb;
  phazor_set_eq(rt.audio, &eq);
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSetParametricEq(
    JNIEnv *env,
    jobject,
    jint bandCount,
    jdoubleArray gainsDb,
    jdoubleArray freqsHz,
    jdoubleArray qFactors,
    jintArray filterTypes,
    jdouble preampDb,
    jboolean autoHeadroom,
    jfloat stereoWidth,
    jfloat balance,
    jboolean enabled) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.audio) return;

  phazor_eq_config_t eq{};
  phazor_eq_get_default_config(&eq, bandCount);
  eq.enabled = (enabled == JNI_TRUE);
  eq.preamp_db = preampDb;
  eq.auto_headroom = (autoHeadroom == JNI_TRUE);
  eq.stereo_width = stereoWidth;
  eq.balance = balance;

  int n = eq.active_bands;
  if (gainsDb) {
    jsize len = env->GetArrayLength(gainsDb);
    jdouble *ptr = env->GetDoubleArrayElements(gainsDb, nullptr);
    if (ptr) {
      for (int i = 0; i < n && i < len && i < PHAZOR_EQ_MAX_BANDS; ++i) {
        eq.ext_gains_db[i] = ptr[i];
        if (i < PHAZOR_EQ_BANDS) eq.band_gains_db[i] = ptr[i];
      }
      env->ReleaseDoubleArrayElements(gainsDb, ptr, JNI_ABORT);
    }
  }
  if (freqsHz) {
    jsize len = env->GetArrayLength(freqsHz);
    jdouble *ptr = env->GetDoubleArrayElements(freqsHz, nullptr);
    if (ptr) {
      for (int i = 0; i < n && i < len && i < PHAZOR_EQ_MAX_BANDS; ++i) eq.ext_freqs_hz[i] = ptr[i];
      env->ReleaseDoubleArrayElements(freqsHz, ptr, JNI_ABORT);
    }
  }
  if (qFactors) {
    jsize len = env->GetArrayLength(qFactors);
    jdouble *ptr = env->GetDoubleArrayElements(qFactors, nullptr);
    if (ptr) {
      for (int i = 0; i < n && i < len && i < PHAZOR_EQ_MAX_BANDS; ++i) eq.ext_q[i] = ptr[i];
      env->ReleaseDoubleArrayElements(qFactors, ptr, JNI_ABORT);
    }
  }
  if (filterTypes) {
    jsize len = env->GetArrayLength(filterTypes);
    jint *ptr = env->GetIntArrayElements(filterTypes, nullptr);
    if (ptr) {
      for (int i = 0; i < n && i < len && i < PHAZOR_EQ_MAX_BANDS; ++i) {
        eq.ext_types[i] = static_cast<phazor_filter_type_t>(ptr[i]);
      }
      env->ReleaseIntArrayElements(filterTypes, ptr, JNI_ABORT);
    }
  }

  phazor_set_eq(rt.audio, &eq);
}

JNIEXPORT jstring JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeGetEmblemSpec(JNIEnv *env, jobject, jstring emblemId) {
  const char *c_id = emblemId ? env->GetStringUTFChars(emblemId, nullptr) : nullptr;
  auto prims = koral::UiIdentityManager::emblem_primitives(c_id ? c_id : "resonance_prism");
  if (c_id) env->ReleaseStringUTFChars(emblemId, c_id);

  std::ostringstream oss;
  for (const auto &p : prims) {
    const char *kind = (p.kind == koral::VectorShapeKind::Circle) ? "C"
                     : (p.kind == koral::VectorShapeKind::RoundedRect) ? "R" : "P";
    oss << kind << "|" << p.color_role << "|" << p.corner_radius << "|";
    for (size_t i = 0; i < p.points.size(); ++i) {
      if (i > 0) oss << ";";
      oss << p.points[i].first << "," << p.points[i].second;
    }
    oss << "\n";
  }
  return env->NewStringUTF(oss.str().c_str());
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSetBs2bPreset(JNIEnv *, jobject, jint preset) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.audio) return;
  phazor_bs2b_config_t cfg{};
  cfg.preset = static_cast<phazor_bs2b_preset_t>(preset);
  phazor_set_bs2b(rt.audio, &cfg);
}

JNIEXPORT jint JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeRenderAudio(JNIEnv *env, jobject, jfloatArray outBuffer, jint frameCount) {
  if (!outBuffer || frameCount <= 0 || frameCount > 65536) return 0;
  auto &rt = runtime();

  /* Lock-free snapshot + active-render refcount prevents holding rt.mu on the audio callback.
   * Control setters (EQ/BS2B) remain externally synchronized pending double-buffered DSP snapshots. */
  rt.active_renders.fetch_add(1, std::memory_order_seq_cst);
  phazor_ctx_t *ctx = rt.audio_snapshot.load(std::memory_order_seq_cst);
  if (!ctx) {
    rt.active_renders.fetch_sub(1, std::memory_order_release);
    return 0;
  }

  jsize arrLen = env->GetArrayLength(outBuffer);
  if (arrLen < frameCount * 2) {
    rt.active_renders.fetch_sub(1, std::memory_order_release);
    return 0;
  }
  jfloat *elems = env->GetFloatArrayElements(outBuffer, nullptr);
  if (!elems) {
    rt.active_renders.fetch_sub(1, std::memory_order_release);
    return 0;
  }
  size_t rendered = phazor_render_frames(ctx, elems, static_cast<size_t>(frameCount));
  env->ReleaseFloatArrayElements(outBuffer, elems, 0);
  rt.active_renders.fetch_sub(1, std::memory_order_release);
  return static_cast<jint>(rendered);
}

JNIEXPORT jint JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeTrackCount(JNIEnv *, jobject) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  return static_cast<jint>(rt.store.tracks().size());
}

JNIEXPORT jint JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeImportCuePlaylist(
    JNIEnv *env, jobject, jstring playlistName, jstring cueText, jstring baseDir) {
  if (!playlistName || !cueText || !baseDir) return 0;
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  const char *c_name = env->GetStringUTFChars(playlistName, nullptr);
  const char *c_cue = env->GetStringUTFChars(cueText, nullptr);
  const char *c_base = env->GetStringUTFChars(baseDir, nullptr);

  uint64_t pid = rt.playlist_mgr.import_from_text(
      c_name ? c_name : "",
      "album.cue",
      c_cue ? c_cue : "",
      c_base ? c_base : "");

  if (c_name) env->ReleaseStringUTFChars(playlistName, c_name);
  if (c_cue) env->ReleaseStringUTFChars(cueText, c_cue);
  if (c_base) env->ReleaseStringUTFChars(baseDir, c_base);

  const auto *pl = rt.playlist_mgr.find_playlist(pid);
  if (pl && !rt.state_path.empty()) {
    rt.store.save_atomic(rt.state_path, &rt.playlist_mgr);
  }
  return pl ? static_cast<jint>(pl->tracks.size()) : 0;
}

JNIEXPORT jstring JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeProbeCodecName(
    JNIEnv *env, jobject, jbyteArray headerBytes, jstring extHint) {
  jsize raw_len = headerBytes ? env->GetArrayLength(headerBytes) : 0;
  jsize len = (raw_len > 0 && raw_len <= 1048576) ? raw_len : 0;
  std::vector<uint8_t> buf(static_cast<size_t>(len));
  if (len > 0) {
    env->GetByteArrayRegion(headerBytes, 0, len, reinterpret_cast<jbyte *>(buf.data()));
  }
  const char *c_ext = extHint ? env->GetStringUTFChars(extHint, nullptr) : nullptr;
  auto probe = koral::CodecRegistry::probe_magic_header(buf, c_ext ? c_ext : "");
  if (c_ext) env->ReleaseStringUTFChars(extHint, c_ext);
  return env->NewStringUTF(probe.codec_name.c_str());
}

JNIEXPORT jintArray JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeScanSilencePoints(
    JNIEnv *env, jobject, jlong trackId, jfloatArray interleavedPcm, jint sampleRate, jint channels) {
  jint out_vals[3] = {0, 0, 0};
  jsize total_samples = interleavedPcm ? env->GetArrayLength(interleavedPcm) : 0;
  if (total_samples > 0 && total_samples <= 38400000 && channels > 0 && channels <= 8 &&
      sampleRate >= 8000 && sampleRate <= 384000) {
    jfloat *ptr = env->GetFloatArrayElements(interleavedPcm, nullptr);
    if (ptr) {
      size_t frames = static_cast<size_t>(total_samples) / static_cast<size_t>(channels);
      auto res = koral::SilenceStreamScanner::scan_buffer(
          static_cast<uint64_t>(trackId),
          ptr,
          frames,
          static_cast<uint32_t>(sampleRate),
          static_cast<uint8_t>(channels));
      env->ReleaseFloatArrayElements(interleavedPcm, ptr, JNI_ABORT);
      if (res.valid) {
        out_vals[0] = static_cast<jint>(res.leading_silence_ms);
        out_vals[1] = static_cast<jint>(res.trailing_silence_ms);
        out_vals[2] = static_cast<jint>(res.low_energy_tail_ms);
        auto &rt = runtime();
        std::lock_guard<std::mutex> lock(rt.mu);
        rt.store.apply_silence_scan(res.track_id,
                                    res.leading_silence_ms,
                                    res.trailing_silence_ms,
                                    res.low_energy_tail_ms,
                                    res.abrupt_ending,
                                    res.progressive_intro,
                                    res.has_reverb_tail,
                                    res.integrated_lufs_est);
      }
    }
  }
  jintArray arr = env->NewIntArray(3);
  if (arr) env->SetIntArrayRegion(arr, 0, 3, out_vals);
  return arr;
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSetReplayGain(
    JNIEnv *,
    jobject,
    jint mode,
    jfloat targetLufs,
    jfloat preampDb,
    jfloat fallbackGainDb,
    jboolean preventClipping,
    jboolean softLimiter,
    jboolean isAlbumContext,
    jfloat trackGainDb,
    jfloat trackPeak,
    jfloat albumGainDb,
    jfloat albumPeak) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.audio) return;

  phazor_rg_config_t rg{};
  if (mode >= 0 && mode <= PHAZOR_RG_AUTO) {
    rg.mode = static_cast<phazor_rg_mode_t>(mode);
  } else {
    rg.mode = PHAZOR_RG_OFF;
  }
  rg.target_lufs = targetLufs;
  rg.preamp_db = preampDb;
  rg.fallback_gain_db = fallbackGainDb;
  rg.prevent_clipping = (preventClipping == JNI_TRUE);
  rg.soft_limiter = (softLimiter == JNI_TRUE);
  rg.is_album_context = (isAlbumContext == JNI_TRUE);
  rg.has_track_tags = (trackGainDb != 0.0f || trackPeak != 1.0f);
  rg.track_gain_db = trackGainDb;
  rg.track_peak = trackPeak;
  rg.album_gain_db = albumGainDb;
  rg.album_peak = albumPeak;
  phazor_set_replaygain(rt.audio, &rg);
}

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSetTrackLyricOffset(
    JNIEnv *, jobject, jlong trackId, jlong offsetMs) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  return rt.store.set_track_lyric_offset(static_cast<uint64_t>(trackId), static_cast<int64_t>(offsetMs))
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jlong JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeGetTrackLyricOffset(
    JNIEnv *, jobject, jlong trackId) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  const auto *t = rt.store.find_track(static_cast<uint64_t>(trackId));
  return t ? static_cast<jlong>(t->lyric_offset_ms) : 0;
}

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeReconfigureBuffers(
    JNIEnv *,
    jobject,
    jint ringBufferMs,
    jint periodFrames,
    jint periodCount,
    jint decodeChunkFrames,
    jint memoryPoolMb,
    jboolean lockMemory,
    jboolean flushDenormals,
    jint posixSchedPolicy,
    jint posixRtPriority,
    jint posixNiceLevel,
    jint cpuAffinity,
    jint oboePerfMode,
    jint oboeSharingMode,
    jint androidBurstFrames) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (!rt.audio) return JNI_FALSE;

  phazor_runtime_buffer_params_t params{};
  params.ring_buffer_ms = ringBufferMs > 0 ? static_cast<uint32_t>(ringBufferMs) : 4000U;
  params.audio_period_frames = periodFrames > 0 ? static_cast<uint32_t>(periodFrames) : 512U;
  params.period_count = periodCount > 0 ? static_cast<uint32_t>(periodCount) : 3U;
  params.decode_chunk_frames = decodeChunkFrames > 0 ? static_cast<uint32_t>(decodeChunkFrames) : 2048U;
  params.prealloc_pool_kb = memoryPoolMb > 0 ? static_cast<uint32_t>(memoryPoolMb) * 1024U : 16384U;
  params.lock_memory_mlock = (lockMemory == JNI_TRUE);
  params.flush_denormals_ftz = (flushDenormals == JNI_TRUE);
  params.posix_sched_policy = static_cast<phazor_posix_sched_t>(posixSchedPolicy);
  params.posix_rt_priority = static_cast<int32_t>(posixRtPriority);
  params.posix_nice_level = static_cast<int32_t>(posixNiceLevel);
  params.cpu_core_affinity = static_cast<phazor_cpu_affinity_t>(cpuAffinity);
  params.android_oboe_perf_mode = static_cast<phazor_oboe_perf_t>(oboePerfMode);
  params.android_oboe_sharing_mode = static_cast<phazor_oboe_sharing_t>(oboeSharingMode);
  params.android_mmap_burst_frames = androidBurstFrames > 0 ? static_cast<uint32_t>(androidBurstFrames) : 128U;

  return phazor_reconfigure_buffers(rt.audio, &params) ? JNI_TRUE : JNI_FALSE;
}


JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativePlayFile(JNIEnv *env, jobject, jstring filePath) {
  if (!filePath) return JNI_FALSE;
  const char *c_path = env->GetStringUTFChars(filePath, nullptr);
  if (!c_path) return JNI_FALSE;
  std::string path(c_path);
  env->ReleaseStringUTFChars(filePath, c_path);

  auto opened = koral::open_audio_decoder(path);
  if (!opened.decoder) return JNI_FALSE;
  const auto info = opened.decoder->info();
  if (info.channels == 0 || info.channels > PHAZOR_MAX_CHANNELS || info.sample_rate == 0) {
    return JNI_FALSE;
  }

  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  stop_playback_locked(rt);
  destroy_audio_locked(rt);

  rt.audio = phazor_create_with_profile(
      info.sample_rate, info.channels, PHAZOR_BACKEND_MINIAUDIO, rt.perf_mode);
  if (!rt.audio) return JNI_FALSE;
  rt.audio_snapshot.store(rt.audio, std::memory_order_release);
  rt.decoder = std::move(opened.decoder);

  phazor_play(rt.audio);
  std::string dev_err;
  const uint32_t period = (rt.perf_mode == PHAZOR_PERF_LOW_SPEC) ? 1024U : 512U;
  if (!rt.output_device.start(rt.audio, info.sample_rate, info.channels, period, &dev_err)) {
    phazor_stop(rt.audio, false);
    rt.decoder.reset();
    return JNI_FALSE;
  }

  rt.decode_stop.store(false, std::memory_order_release);
  rt.pending_seek_frame.store(-1, std::memory_order_release);
  rt.playing_flag.store(true, std::memory_order_release);

  phazor_ctx_t *ctx = rt.audio;
  koral::AudioDecoder *dec = rt.decoder.get();
  const uint8_t ch = info.channels;
  rt.decode_thread = std::thread([&rt, ctx, dec, ch]() {
    constexpr size_t kChunk = 2048;
    std::vector<float> buf(kChunk * ch);
    while (!rt.decode_stop.load(std::memory_order_acquire)) {
      const int64_t seek_req = rt.pending_seek_frame.exchange(-1, std::memory_order_acq_rel);
      if (seek_req >= 0) {
        dec->seek_frame(static_cast<uint64_t>(seek_req));
      }
      const size_t got = dec->read_frames_f32(buf.data(), kChunk);
      if (got == 0) {
        phazor_mark_primary_eos(ctx, false);
        break;
      }
      size_t pushed = 0;
      while (pushed < got && !rt.decode_stop.load(std::memory_order_acquire)) {
        const size_t n = phazor_push_primary_pcm(ctx, buf.data() + pushed * ch, got - pushed);
        if (n == 0) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } else {
          pushed += n;
        }
      }
    }
    rt.playing_flag.store(false, std::memory_order_release);
  });
  return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativePausePlayback(JNIEnv *, jobject) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (rt.audio) {
    phazor_pause(rt.audio, true);
    rt.playing_flag.store(false, std::memory_order_release);
  }
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeResumePlayback(JNIEnv *, jobject) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  if (rt.audio) {
    phazor_play(rt.audio);
    rt.playing_flag.store(true, std::memory_order_release);
  }
}

JNIEXPORT void JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeStopPlayback(JNIEnv *, jobject) {
  auto &rt = runtime();
  std::lock_guard<std::mutex> lock(rt.mu);
  stop_playback_locked(rt);
}

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeSeekFrame(JNIEnv *, jobject, jlong frameIndex) {
  if (frameIndex < 0) return JNI_FALSE;
  auto &rt = runtime();
  if (!rt.playing_flag.load(std::memory_order_acquire)) return JNI_FALSE;
  rt.pending_seek_frame.store(static_cast<int64_t>(frameIndex), std::memory_order_release);
  return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_koral_audioplayer_NativeBridge_nativeIsPlaying(JNIEnv *, jobject) {
  return runtime().playing_flag.load(std::memory_order_acquire) ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
