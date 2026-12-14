// The two secret stores of Linux: the Secret Service (libsecret) and the file that stands in for
// it.
#pragma once

#include <filesystem>
#include <memory>

#include "platform/Secrets.h"

namespace rr3::platform {

// the desktop's Secret Service, or none when it does not answer (or the build has no libsecret)
std::unique_ptr<Secrets> secretService();
// <folder>/tokens.json, readable and writable by the player only
std::unique_ptr<Secrets> fileSecrets(const std::filesystem::path& folder);

}  // namespace rr3::platform
