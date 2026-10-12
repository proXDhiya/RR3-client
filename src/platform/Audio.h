// The PC's sound output for the game: 16-bit (or 8-bit) PCM queued to the default device.
#pragma once

#include <cstdint>
#include <memory>

namespace rr3::platform {

class AudioOutput {
 public:
  virtual ~AudioOutput() = default;
  virtual void queue(const void* data, std::uint32_t bytes) = 0;
  virtual std::uint32_t queued() const = 0;  // bytes not played yet
};

// the default device at this format; null when the PC has no sound output (the game then plays silently)
std::unique_ptr<AudioOutput> openAudio(int rate, int channels, int bits);

}  // namespace rr3::platform
