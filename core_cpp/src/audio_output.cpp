#include "koral/audio_output.hpp"

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#include "miniaudio.h"

#include <cstring>

namespace koral {

struct AudioOutputDevice::Impl {
  ma_context context{};
  bool context_ready = false;
  ma_device device{};
  phazor_ctx_t *ctx = nullptr;
};

namespace {

/* Real-time device callback: zero malloc, zero mutex, zero I/O. */
void koral_ma_data_callback(ma_device *pDevice,
                            void *pOutput,
                            const void * /*pInput*/,
                            ma_uint32 frameCount) {
  auto *ctx = static_cast<phazor_ctx_t *>(pDevice->pUserData);
  if (!ctx || !pOutput) return;
  auto *out_f32 = static_cast<float *>(pOutput);
  const size_t rendered = phazor_render_frames(ctx, out_f32, static_cast<size_t>(frameCount));
  if (rendered < static_cast<size_t>(frameCount)) {
    const size_t ch = static_cast<size_t>(pDevice->playback.channels);
    const size_t rem = (static_cast<size_t>(frameCount) - rendered) * ch;
    std::memset(out_f32 + rendered * ch, 0, rem * sizeof(float));
  }
}

} // namespace

AudioOutputDevice::AudioOutputDevice() : impl_(std::make_unique<Impl>()) {}

AudioOutputDevice::~AudioOutputDevice() {
  stop();
}

std::vector<PlaybackDeviceInfo> AudioOutputDevice::list_playback_devices(std::string *out_error) {
  std::vector<PlaybackDeviceInfo> out;
  ma_context ctx{};
  if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) {
    if (out_error) *out_error = "miniaudio ma_context_init failed";
    return out;
  }
  ma_device_info *pb_infos = nullptr;
  ma_uint32 pb_count = 0;
  if (ma_context_get_devices(&ctx, &pb_infos, &pb_count, nullptr, nullptr) == MA_SUCCESS) {
    for (ma_uint32 i = 0; i < pb_count; ++i) {
      PlaybackDeviceInfo info;
      info.index = static_cast<int>(i);
      info.name = pb_infos[i].name;
      info.is_default = (pb_infos[i].isDefault == MA_TRUE);
      out.push_back(std::move(info));
    }
  } else if (out_error) {
    *out_error = "miniaudio ma_context_get_devices failed";
  }
  ma_context_uninit(&ctx);
  return out;
}

bool AudioOutputDevice::start(phazor_ctx_t *ctx,
                              uint32_t sample_rate,
                              uint8_t channels,
                              uint32_t period_frames,
                              std::string *out_error,
                              int device_index) {
  if (running_) stop();
  if (!ctx || sample_rate == 0 || channels == 0 || channels > PHAZOR_MAX_CHANNELS) {
    if (out_error) *out_error = "Invalid audio output parameters";
    return false;
  }

  impl_->ctx = ctx;

  ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
  cfg.playback.format = ma_format_f32;
  cfg.playback.channels = channels;
  cfg.sampleRate = sample_rate;
  cfg.periodSizeInFrames = period_frames;
  cfg.dataCallback = koral_ma_data_callback;
  cfg.pUserData = ctx;

  ma_context *ctx_ptr = nullptr;
  if (device_index >= 0) {
    if (ma_context_init(nullptr, 0, nullptr, &impl_->context) != MA_SUCCESS) {
      if (out_error) *out_error = "miniaudio ma_context_init failed";
      impl_->ctx = nullptr;
      return false;
    }
    impl_->context_ready = true;
    ma_device_info *pb_infos = nullptr;
    ma_uint32 pb_count = 0;
    if (ma_context_get_devices(&impl_->context, &pb_infos, &pb_count, nullptr, nullptr) != MA_SUCCESS ||
        static_cast<ma_uint32>(device_index) >= pb_count) {
      if (out_error) *out_error = "Invalid playback device index: " + std::to_string(device_index);
      ma_context_uninit(&impl_->context);
      impl_->context_ready = false;
      impl_->ctx = nullptr;
      return false;
    }
    cfg.playback.pDeviceID = &pb_infos[device_index].id;
    ctx_ptr = &impl_->context;
  }

  ma_result init_res = ma_device_init(ctx_ptr, &cfg, &impl_->device);
  if (init_res != MA_SUCCESS) {
    if (out_error) {
      *out_error = "miniaudio ma_device_init failed (code " + std::to_string(static_cast<int>(init_res)) + ")";
    }
    if (impl_->context_ready) {
      ma_context_uninit(&impl_->context);
      impl_->context_ready = false;
    }
    impl_->ctx = nullptr;
    return false;
  }

  ma_result start_res = ma_device_start(&impl_->device);
  if (start_res != MA_SUCCESS) {
    ma_device_uninit(&impl_->device);
    if (impl_->context_ready) {
      ma_context_uninit(&impl_->context);
      impl_->context_ready = false;
    }
    if (out_error) {
      *out_error = "miniaudio ma_device_start failed (code " + std::to_string(static_cast<int>(start_res)) + ")";
    }
    impl_->ctx = nullptr;
    return false;
  }

  sample_rate_ = impl_->device.sampleRate;
  channels_ = static_cast<uint8_t>(impl_->device.playback.channels);
  running_ = true;
  return true;
}

void AudioOutputDevice::stop() {
  if (!running_) return;
  ma_device_uninit(&impl_->device);
  if (impl_->context_ready) {
    ma_context_uninit(&impl_->context);
    impl_->context_ready = false;
  }
  impl_->ctx = nullptr;
  running_ = false;
  sample_rate_ = 0;
  channels_ = 0;
}

} // namespace koral
