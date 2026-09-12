// Test material: zip archives and compiled manifests made in memory, and a game folder on disk.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace rr3::test {

using Bytes = std::vector<std::uint8_t>;

struct ZipEntry {
  std::string name;
  Bytes data;
  bool deflate = false;
};

Bytes zip(const std::vector<ZipEntry>& entries);

// A compiled XML document of one <element> with attributes of text, as aapt writes it.
Bytes manifest(const std::string& element,
               const std::vector<std::pair<std::string, std::string>>& attributes,
               bool utf8 = false);

// An APK with the game's libraries and a manifest of this versionName.
Bytes apk(const std::string& versionName);

// A fresh empty folder under the system's temporary folder, removed when the object goes.
class TempFolder {
 public:
  TempFolder();
  ~TempFolder();
  TempFolder(const TempFolder&) = delete;
  TempFolder& operator=(const TempFolder&) = delete;
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

// A complete game folder: the APK and every file of the game data the check needs.
void makeGame(const std::filesystem::path& folder, const std::string& versionName = "14.0.1");

void write(const std::filesystem::path& file, const Bytes& bytes);

}  // namespace rr3::test
