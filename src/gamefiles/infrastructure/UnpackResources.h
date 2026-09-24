// What Android's UnpackAssetsActivity does before the game starts. The APK carries the
// game's base resources (raw/res: res/xR.zip, raw/checksum: res/-v.md5); they are unpacked into
// <external files>/apk once, and again only when the APK's checksum changes. The APK is only read.
#pragma once

#include <filesystem>
#include <string>

#include "gamefiles/domain/GameCheck.h"

namespace rr3::gamefiles {

struct UnpackReport {
  bool unpacked = false;  // false: already there, the checksum matched
  std::size_t files = 0;
  std::string error;  // empty when it worked
};

class UnpackResources {
 public:
  explicit UnpackResources(const GameFolder& game) : game_(game) {}
  UnpackReport run(const std::filesystem::path& target) const;

  static constexpr const char* kResources = "res/xR.zip";
  static constexpr const char* kChecksum = "res/-v.md5";

 private:
  const GameFolder& game_;
};

}  // namespace rr3::gamefiles
