// What the game needs in the game folder, and what a check of the folder found.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gamefiles/domain/ApkVersion.h"

namespace rr3::gamefiles {

// The game folder as the check sees it: the APK's entries and the data's files.
class GameFolder {
 public:
  virtual ~GameFolder() = default;
  virtual bool hasApk() const = 0;
  virtual bool apkHas(const std::string& entry) const = 0;
  // The versionName of the APK's manifest, or nothing when it cannot be read.
  virtual std::optional<std::string> apkVersionName() const = 0;
  // The bytes of an entry of the APK (a library, the manifest), or nothing when it is absent.
  virtual std::optional<std::vector<std::uint8_t>> apkEntry(const std::string& entry) const = 0;
  // A file or folder of the game data, by its path under the data folder.
  virtual bool dataHas(const std::string& path) const = 0;
};

// The libraries the game loads, inside the APK.
inline constexpr std::array<std::string_view, 4> kRequiredLibraries = {
    "lib/arm64-v8a/libRealRacing3.so", "lib/arm64-v8a/libc++_shared.so",
    "lib/arm64-v8a/libfmodex.so", "lib/arm64-v8a/libNimble.so"};

// Files of the downloaded game data the game reads first, under the data folder.
inline constexpr std::array<std::string_view, 4> kRequiredData = {
    ".depot/data.bin", ".depot/economy.bin", ".depot/asset_packs.cfg", ".depot/audio"};

struct GameReport {
  std::optional<ApkVersion> version;
  std::vector<std::string> missing;  // what is not there, in the words shown to the player

  // The game may start only with every file there and a version read.
  bool complete() const { return missing.empty() && version.has_value(); }
};

GameReport check(const GameFolder& folder);

}  // namespace rr3::gamefiles
