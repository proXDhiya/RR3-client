#include "platform/linux/LinuxSecrets.h"

namespace rr3::platform {

std::unique_ptr<Secrets> secrets(const std::filesystem::path& fallbackFolder) {
  if (auto keyring = secretService()) return keyring;
  return fileSecrets(fallbackFolder);
}

}  // namespace rr3::platform
