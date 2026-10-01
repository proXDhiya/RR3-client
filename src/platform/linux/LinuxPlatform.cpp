// The Linux platform: XDG base directories.
#include <cstdlib>
#include <string>

#include "platform/Platform.h"

namespace rr3::platform {
namespace {

constexpr const char* kApplication = "rr3-client";

std::filesystem::path home() {
  const char* home = std::getenv("HOME");  // NOLINT(concurrency-mt-unsafe): read once at start
  return home != nullptr ? std::filesystem::path(home) : std::filesystem::current_path();
}

// $variable when it is set to an absolute path, else the fallback under the home folder.
std::filesystem::path xdg(const char* variable, const std::filesystem::path& fallback) {
  const char* value = std::getenv(variable);  // NOLINT(concurrency-mt-unsafe): read once at start
  if (value != nullptr && std::filesystem::path(value).is_absolute()) {
    return std::filesystem::path(value) / kApplication;
  }
  return home() / fallback / kApplication;
}

class LinuxPlatform final : public Platform {
 public:
  std::string aid(const std::string& name) const override {
    const char* value = std::getenv(name.c_str());
    return value == nullptr ? std::string() : std::string(value);
  }
  Folders folders() const override {
    auto state = xdg("XDG_STATE_HOME", std::filesystem::path(".local") / "state");
    return {xdg("XDG_DATA_HOME", std::filesystem::path(".local") / "share"),
            xdg("XDG_CONFIG_HOME", ".config"), state / "logs"};
  }
};

}  // namespace

std::unique_ptr<Platform> current() { return std::make_unique<LinuxPlatform>(); }

}  // namespace rr3::platform
