// A build without libsecret: no keyring, the file stands in.
#include "platform/linux/LinuxSecrets.h"

namespace rr3::platform {

std::unique_ptr<Secrets> secretService() { return nullptr; }

}  // namespace rr3::platform
