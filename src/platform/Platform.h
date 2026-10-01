// The operating system as the rest of the client sees it. Each system is one implementation, today
// only platform/linux.
#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace rr3::platform {

// Where the client keeps its files.
struct Folders {
  std::filesystem::path data;    // the game's files and the profiles' saves
  std::filesystem::path config;  // settings
  std::filesystem::path logs;    // logs and crash reports
};

class Platform {
 public:
  virtual ~Platform() = default;
  virtual Folders folders() const = 0;
  // a test or debug aid set in the environment (RR3_SHOTS, RR3_JAVA_TRACE), empty when unset
  virtual std::string aid(const std::string& name) const = 0;
};

// The platform of the system the client was built for.
std::unique_ptr<Platform> current();

}  // namespace rr3::platform
