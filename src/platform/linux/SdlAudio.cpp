// The Linux sound output, through SDL audio.
#include <SDL.h>

#include "platform/Audio.h"

namespace rr3::platform {
namespace {

class SdlAudio final : public AudioOutput {
 public:
  explicit SdlAudio(SDL_AudioDeviceID device) : device_(device) {}
  ~SdlAudio() override { SDL_CloseAudioDevice(device_); }
  SdlAudio(const SdlAudio&) = delete;
  SdlAudio& operator=(const SdlAudio&) = delete;
  void queue(const void* data, std::uint32_t bytes) override { SDL_QueueAudio(device_, data, bytes); }
  std::uint32_t queued() const override { return SDL_GetQueuedAudioSize(device_); }

 private:
  SDL_AudioDeviceID device_;
};

}  // namespace

std::unique_ptr<AudioOutput> openAudio(int rate, int channels, int bits) {
  if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return nullptr;
  constexpr int kSamples = 1024;
  SDL_AudioSpec want{};
  SDL_AudioSpec have{};
  want.freq = rate;
  want.format = bits == 8 ? AUDIO_U8 : AUDIO_S16LSB;
  want.channels = static_cast<Uint8>(channels);
  want.samples = kSamples;
  auto device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (device == 0) return nullptr;
  SDL_PauseAudioDevice(device, 0);
  return std::make_unique<SdlAudio>(device);
}

}  // namespace rr3::platform
