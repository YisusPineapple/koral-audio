#include "koral/audio_decoder.hpp"

#include "dr_flac.h"
#include "dr_mp3.h"
#include "dr_wav.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#ifdef KORAL_HAS_OPUSFILE
#include <opusfile.h>
#endif

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <limits>
#include <utility>

namespace koral {

namespace {

std::string lower_ext_from_string(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (!s.empty() && s[0] != '.') {
    s.insert(s.begin(), '.');
  }
  return s;
}

std::string file_ext_lower(const std::string &path) {
  std::filesystem::path p(path);
  return lower_ext_from_string(p.extension().string());
}

class DrWavDecoder final : public AudioDecoder {
public:
  ~DrWavDecoder() override {
    if (open_) {
      drwav_uninit(&wav_);
      open_ = false;
    }
  }

  bool open(const std::string &path, std::string &err) {
    if (!drwav_init_file(&wav_, path.c_str(), nullptr)) {
      err = "dr_wav failed to open file: " + path;
      return false;
    }
    if (wav_.channels == 0 || wav_.channels > 16 || wav_.sampleRate == 0) {
      drwav_uninit(&wav_);
      err = "WAV has unsupported channel count or sample rate: " + path;
      return false;
    }
    info_.sample_rate = wav_.sampleRate;
    info_.channels = static_cast<uint8_t>(wav_.channels);
    info_.total_frames = wav_.totalPCMFrameCount;
    info_.codec_name = "WAV/PCM (dr_wav)";
    open_ = true;
    return true;
  }

  bool is_open() const override { return open_; }
  const DecoderInfo &info() const override { return info_; }

  size_t read_frames_f32(float *out_interleaved, size_t max_frames) override {
    if (!open_ || !out_interleaved || max_frames == 0) return 0;
    return static_cast<size_t>(
        drwav_read_pcm_frames_f32(&wav_, static_cast<drwav_uint64>(max_frames), out_interleaved));
  }

  bool seek_frame(uint64_t frame_index) override {
    if (!open_) return false;
    return drwav_seek_to_pcm_frame(&wav_, static_cast<drwav_uint64>(frame_index)) == DRWAV_TRUE;
  }

private:
  drwav wav_{};
  DecoderInfo info_;
  bool open_ = false;
};

class DrFlacDecoder final : public AudioDecoder {
public:
  ~DrFlacDecoder() override {
    if (flac_) {
      drflac_close(flac_);
      flac_ = nullptr;
    }
  }

  bool open(const std::string &path, std::string &err) {
    flac_ = drflac_open_file(path.c_str(), nullptr);
    if (!flac_) {
      err = "dr_flac failed to open file: " + path;
      return false;
    }
    if (flac_->channels == 0 || flac_->channels > 16 || flac_->sampleRate == 0) {
      drflac_close(flac_);
      flac_ = nullptr;
      err = "FLAC has unsupported channel count or sample rate: " + path;
      return false;
    }
    info_.sample_rate = flac_->sampleRate;
    info_.channels = static_cast<uint8_t>(flac_->channels);
    info_.total_frames = flac_->totalPCMFrameCount;
    info_.codec_name = "FLAC (dr_flac)";
    return true;
  }

  bool is_open() const override { return flac_ != nullptr; }
  const DecoderInfo &info() const override { return info_; }

  size_t read_frames_f32(float *out_interleaved, size_t max_frames) override {
    if (!flac_ || !out_interleaved || max_frames == 0) return 0;
    return static_cast<size_t>(
        drflac_read_pcm_frames_f32(flac_, static_cast<drflac_uint64>(max_frames), out_interleaved));
  }

  bool seek_frame(uint64_t frame_index) override {
    if (!flac_) return false;
    return drflac_seek_to_pcm_frame(flac_, static_cast<drflac_uint64>(frame_index)) == DRFLAC_TRUE;
  }

private:
  drflac *flac_ = nullptr;
  DecoderInfo info_;
};

class DrMp3Decoder final : public AudioDecoder {
public:
  ~DrMp3Decoder() override {
    if (open_) {
      drmp3_uninit(&mp3_);
      open_ = false;
    }
  }

  bool open(const std::string &path, std::string &err) {
    if (!drmp3_init_file(&mp3_, path.c_str(), nullptr)) {
      err = "dr_mp3 failed to open file: " + path;
      return false;
    }
    if (mp3_.channels == 0 || mp3_.channels > 16 || mp3_.sampleRate == 0) {
      drmp3_uninit(&mp3_);
      err = "MP3 has unsupported channel count or sample rate: " + path;
      return false;
    }
    info_.sample_rate = mp3_.sampleRate;
    info_.channels = static_cast<uint8_t>(mp3_.channels);
    info_.total_frames = drmp3_get_pcm_frame_count(&mp3_);
    drmp3_seek_to_pcm_frame(&mp3_, 0);
    info_.codec_name = "MP3 (dr_mp3)";
    open_ = true;
    return true;
  }

  bool is_open() const override { return open_; }
  const DecoderInfo &info() const override { return info_; }

  size_t read_frames_f32(float *out_interleaved, size_t max_frames) override {
    if (!open_ || !out_interleaved || max_frames == 0) return 0;
    return static_cast<size_t>(
        drmp3_read_pcm_frames_f32(&mp3_, static_cast<drmp3_uint64>(max_frames), out_interleaved));
  }

  bool seek_frame(uint64_t frame_index) override {
    if (!open_) return false;
    return drmp3_seek_to_pcm_frame(&mp3_, static_cast<drmp3_uint64>(frame_index)) == DRMP3_TRUE;
  }

private:
  drmp3 mp3_{};
  DecoderInfo info_;
  bool open_ = false;
};

class StbVorbisDecoder final : public AudioDecoder {
public:
  ~StbVorbisDecoder() override {
    if (vorbis_) {
      stb_vorbis_close(vorbis_);
      vorbis_ = nullptr;
    }
  }

  bool open(const std::string &path, std::string &err) {
    int vorb_err = 0;
    vorbis_ = stb_vorbis_open_filename(path.c_str(), &vorb_err, nullptr);
    if (!vorbis_) {
      err = "stb_vorbis failed to open file (err=" + std::to_string(vorb_err) + "): " + path;
      return false;
    }
    stb_vorbis_info vi = stb_vorbis_get_info(vorbis_);
    if (vi.channels <= 0 || vi.channels > 16 || vi.sample_rate == 0) {
      stb_vorbis_close(vorbis_);
      vorbis_ = nullptr;
      err = "OGG Vorbis has unsupported channel count or sample rate: " + path;
      return false;
    }
    info_.sample_rate = vi.sample_rate;
    info_.channels = static_cast<uint8_t>(vi.channels);
    info_.total_frames = stb_vorbis_stream_length_in_samples(vorbis_);
    info_.codec_name = "Vorbis (stb_vorbis)";
    return true;
  }

  bool is_open() const override { return vorbis_ != nullptr; }
  const DecoderInfo &info() const override { return info_; }

  size_t read_frames_f32(float *out_interleaved, size_t max_frames) override {
    if (!vorbis_ || !out_interleaved || max_frames == 0 || info_.channels == 0) return 0;
    const size_t max_floats = max_frames * static_cast<size_t>(info_.channels);
    if (max_floats > static_cast<size_t>(std::numeric_limits<int>::max())) {
      return 0;
    }
    const int got = stb_vorbis_get_samples_float_interleaved(
        vorbis_,
        static_cast<int>(info_.channels),
        out_interleaved,
        static_cast<int>(max_floats));
    return got > 0 ? static_cast<size_t>(got) : 0;
  }

  bool seek_frame(uint64_t frame_index) override {
    if (!vorbis_) return false;
    if (frame_index > static_cast<uint64_t>(std::numeric_limits<unsigned int>::max())) {
      return false;
    }
    return stb_vorbis_seek_frame(vorbis_, static_cast<unsigned int>(frame_index)) != 0;
  }

private:
  stb_vorbis *vorbis_ = nullptr;
  DecoderInfo info_;
};


#ifdef KORAL_HAS_OPUSFILE
class OpusfileDecoder final : public AudioDecoder {
public:
  ~OpusfileDecoder() override {
    if (opus_) {
      op_free(opus_);
      opus_ = nullptr;
    }
  }

  bool open(const std::string &path, std::string &err) {
    int op_err = 0;
    opus_ = op_open_file(path.c_str(), &op_err);
    if (!opus_) {
      err = "opusfile failed to open file (err=" + std::to_string(op_err) + "): " + path;
      return false;
    }
    const int ch = op_channel_count(opus_, -1);
    if (ch <= 0 || ch > 8) {
      op_free(opus_);
      opus_ = nullptr;
      err = "Opus has unsupported channel count: " + path;
      return false;
    }
    info_.sample_rate = 48000;
    info_.channels = static_cast<uint8_t>(ch);
    const ogg_int64_t total = op_pcm_total(opus_, -1);
    info_.total_frames = (total > 0) ? static_cast<uint64_t>(total) : 0;
    info_.codec_name = "Opus (libopusfile)";
    return true;
  }

  bool is_open() const override { return opus_ != nullptr; }
  const DecoderInfo &info() const override { return info_; }

  size_t read_frames_f32(float *out_interleaved, size_t max_frames) override {
    if (!opus_ || !out_interleaved || max_frames == 0 || info_.channels == 0) return 0;
    const size_t max_floats = max_frames * static_cast<size_t>(info_.channels);
    if (max_floats > static_cast<size_t>(std::numeric_limits<int>::max())) return 0;
    const int got = op_read_float(opus_, out_interleaved, static_cast<int>(max_floats), nullptr);
    return got > 0 ? static_cast<size_t>(got) : 0;
  }

  bool seek_frame(uint64_t frame_index) override {
    if (!opus_) return false;
    return op_pcm_seek(opus_, static_cast<ogg_int64_t>(frame_index)) == 0;
  }

private:
  OggOpusFile *opus_ = nullptr;
  DecoderInfo info_;
};
#endif

} // namespace

bool is_decoder_extension_supported(const std::string &ext) {
  const std::string le = lower_ext_from_string(ext);
  if (le == ".wav" || le == ".wave" || le == ".flac" ||
      le == ".mp3" || le == ".ogg" || le == ".oga" || le == ".vorbis") {
    return true;
  }
#ifdef KORAL_HAS_OPUSFILE
  if (le == ".opus") return true;
#endif
  return false;
}

DecoderOpenResult open_audio_decoder(const std::string &path) {
  DecoderOpenResult out;
  if (path.empty()) {
    out.error = "Empty audio file path";
    return out;
  }
  const std::string ext = file_ext_lower(path);
  if (ext == ".m4a" || ext == ".aac" || ext == ".mp4") {
    out.error = "AAC/M4A decoding is not supported in Phase 1 (decision §8.1)";
    return out;
  }
  if (ext == ".opus") {
#ifdef KORAL_HAS_OPUSFILE
    auto dec = std::make_unique<OpusfileDecoder>();
    if (dec->open(path, out.error)) out.decoder = std::move(dec);
    return out;
#else
    out.error = "Opus decoding requires optional libopusfile (-DKORAL_ENABLE_OPUS=ON)";
    return out;
#endif
  }
  if (ext == ".wav" || ext == ".wave") {
    auto dec = std::make_unique<DrWavDecoder>();
    if (dec->open(path, out.error)) out.decoder = std::move(dec);
    return out;
  }
  if (ext == ".flac") {
    auto dec = std::make_unique<DrFlacDecoder>();
    if (dec->open(path, out.error)) out.decoder = std::move(dec);
    return out;
  }
  if (ext == ".mp3") {
    auto dec = std::make_unique<DrMp3Decoder>();
    if (dec->open(path, out.error)) out.decoder = std::move(dec);
    return out;
  }
  if (ext == ".ogg" || ext == ".oga" || ext == ".vorbis") {
    auto dec = std::make_unique<StbVorbisDecoder>();
    if (dec->open(path, out.error)) out.decoder = std::move(dec);
    return out;
  }
  out.error = "Unsupported audio format extension: " + (ext.empty() ? "(none)" : ext);
  return out;
}

} // namespace koral
