// A build without the game window has no sound output either: the game plays silently.
#include "platform/Audio.h"

namespace rr3::platform {

std::unique_ptr<AudioOutput> openAudio(int, int, int) { return nullptr; }

}  // namespace rr3::platform
