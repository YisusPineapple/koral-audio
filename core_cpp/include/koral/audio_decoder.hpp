#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace koral {

struct DecoderInfo {
  uint32_t sample_rate = 0;
  uint8_t channels = 0;
  uint64_t total_frames = 0; /* 0 if unknown/streaming */
  std::string codec_name;
};

/*
 * Offline streaming audio decoder interface producing interleaved float32 PCM.
 * Supported in Phase 1 (decision §8.1): WAV (dr_wav), FLAC (dr_flac),
 * MP3 (dr_mp3), and OGG Vorbis (stb_vorbis).
 * M4A/AAC is explicitly unsupported in this phase.
 * Opus requires linking optional libopus (not bundled).
 */
class AudioDecoder {
public:
  virtual ~AudioDecoder() = default;

  virtual bool is_open() const = 0;
  virtual const DecoderInfo &info() const = 0;
  virtual size_t read_frames_f32(float *out_interleaved, size_t max_frames) = 0;
  virtual bool seek_frame(uint64_t frame_index) = 0;
};

struct DecoderOpenResult {
  std::unique_ptr<AudioDecoder> decoder;
  std::string error;
};

bool is_decoder_extension_supported(const std::string &ext);
DecoderOpenResult open_audio_decoder(const std::string &path);

} // namespace koral
