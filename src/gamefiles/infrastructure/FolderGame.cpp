#include "gamefiles/infrastructure/FolderGame.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "gamefiles/infrastructure/BinaryXml.h"

namespace rr3::gamefiles {

FolderGame::FolderGame(std::filesystem::path folder) : folder_(std::move(folder)) {
  std::error_code error;
  std::vector<std::filesystem::path> apks;
  for (const auto& entry : std::filesystem::directory_iterator(folder_, error)) {
    if (entry.is_regular_file(error) && entry.path().extension() == ".apk") {
      apks.push_back(entry.path());
    }
  }
  std::sort(apks.begin(), apks.end());  // the same APK every time when there are several
  for (const auto& path : apks) {
    apk_ = ZipArchive::open(path);
    if (apk_.has_value() && apk_->has("AndroidManifest.xml")) {
      apkPath_ = path;
      return;
    }
    apk_.reset();
  }
}

bool FolderGame::apkHas(const std::string& entry) const {
  return apk_.has_value() && apk_->has(entry);
}

std::optional<std::string> FolderGame::apkVersionName() const {
  if (!apk_.has_value()) {
    return std::nullopt;
  }
  auto manifest = apk_->read("AndroidManifest.xml");
  if (!manifest.has_value()) {
    return std::nullopt;
  }
  return binaryXmlAttribute(*manifest, "manifest", "versionName");
}

std::optional<std::vector<std::uint8_t>> FolderGame::apkEntry(const std::string& entry) const {
  return apk_.has_value() ? apk_->read(entry) : std::nullopt;
}

bool FolderGame::dataHas(const std::string& path) const {
  std::error_code error;
  return std::filesystem::exists(folder_ / "files" / std::filesystem::path(path), error);
}

}  // namespace rr3::gamefiles
