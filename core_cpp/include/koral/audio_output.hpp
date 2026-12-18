#pragma once

#include "phazor_ng.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace koral {

struct PlaybackDeviceInfo {
  int index = -1;
  std::string name;
  bool is_default = false;
};

/*
 * Cross-platform audio output device backed by miniaudio (ma_device),
 * supporting Linux (ALSA/PulseAudio/JACK via dlopen) and Android (AAudio/OpenSL ES).
 * The real-time audio callback invokes phazor_render_frames only:
 * zero malloc, zero mutex, zero I/O.
 */
class AudioOutputDevice {
public:
  AudioOutputDevice();
  ~AudioOutputDevice();

  AudioOutputDevice(const AudioOutputDevice &) = delete;
  AudioOutputDevice &operator=(const AudioOutputDevice &) = delete;

  static std::vector<PlaybackDeviceInfo> list_playback_devices(std::string *out_error = nullptr);

  bool start(phazor_ctx_t *ctx,
             uint32_t sample_rate,
             uint8_t channels,
             uint32_t period_frames = 512,
             std::string *out_error = nullptr,
             int device_index = -1);
  void stop();

  bool is_running() const { return running_; }
  uint32_t sample_rate() const { return sample_rate_; }
  uint8_t channels() const { return channels_; }

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool running_ = false;
  uint32_t sample_rate_ = 0;
  uint8_t channels_ = 0;
};

} // namespace koral
