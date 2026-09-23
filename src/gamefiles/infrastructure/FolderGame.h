// The game folder on disk: the player's APK and, under files/, the game data the game downloaded.
//   game/<anything>.apk
//   game/files/.depot/...
#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "gamefiles/domain/GameCheck.h"
#include "gamefiles/infrastructure/ZipArchive.h"

namespace rr3::gamefiles {

class FolderGame final : public GameFolder {
 public:
  explicit FolderGame(std::filesystem::path folder);

  bool hasApk() const override { return apk_.has_value(); }
  const std::filesystem::path& apkPath() const { return apkPath_; }
  bool apkHas(const std::string& entry) const override;
  std::optional<std::string> apkVersionName() const override;
  std::optional<std::vector<std::uint8_t>> apkEntry(const std::string& entry) const override;
  bool dataHas(const std::string& path) const override;

 private:
  std::filesystem::path folder_;
  std::optional<ZipArchive> apk_;
  std::filesystem::path apkPath_;
};

}  // namespace rr3::gamefiles
