// A zip archive (an APK is one) read from its central directory: the entries' names, and one
// entry's bytes, stored or deflated.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace rr3::gamefiles {

class ZipArchive {
 public:
  // The archive at this path, or nothing when it is not a readable zip.
  static std::optional<ZipArchive> open(const std::filesystem::path& path);
  // An archive held in memory.
  static std::optional<ZipArchive> fromBytes(std::vector<std::uint8_t> bytes);

  bool has(const std::string& name) const;
  // every entry's name, in the archive's order
  std::vector<std::string> names() const;
  // The entry's bytes, or nothing when it is absent, damaged or too large.
  std::optional<std::vector<std::uint8_t>> read(const std::string& name) const;

  // The largest entry read into memory: the game's own library is about 50 MB.
  static constexpr std::uint32_t kMaxEntry = std::uint32_t{256} * 1024 * 1024;

 private:
  struct Entry {
    std::string name;
    std::uint16_t method;
    std::uint32_t compressedSize;
    std::uint32_t size;
    std::uint32_t localHeader;
  };

  explicit ZipArchive(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {}
  bool readDirectory();
  const Entry* find(const std::string& name) const;

  std::vector<std::uint8_t> bytes_;
  std::vector<Entry> entries_;
};

}  // namespace rr3::gamefiles
