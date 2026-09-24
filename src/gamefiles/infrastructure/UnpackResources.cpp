#include "gamefiles/infrastructure/UnpackResources.h"

#include <fstream>
#include <iterator>
#include <sstream>

#include "gamefiles/infrastructure/ZipArchive.h"

namespace rr3::gamefiles {
namespace {

std::string firstLine(const std::string& text) { return text.substr(0, text.find('\n')); }

// a name inside the zip as a path below the target, or nothing when it would climb out
std::optional<std::filesystem::path> inside(const std::string& name) {
  auto relative = std::filesystem::path(name).lexically_normal();
  if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
    return std::nullopt;
  }
  return relative;
}

}  // namespace

UnpackReport UnpackResources::run(const std::filesystem::path& target) const {
  UnpackReport report;
  auto checksum = game_.apkEntry(kChecksum);
  auto resources = game_.apkEntry(kResources);
  if (!checksum || !resources) {
    report.error = "the APK has no base resources (res/xR.zip)";
    return report;
  }
  std::string want(checksum->begin(), checksum->end());
  auto have = target / "checksum.md5";
  std::ifstream old(have, std::ios::binary);
  std::string seen((std::istreambuf_iterator<char>(old)), std::istreambuf_iterator<char>());
  if (!seen.empty() && firstLine(seen) == firstLine(want)) {
    return report;
  }
  auto archive = ZipArchive::fromBytes(std::move(*resources));
  if (!archive) {
    report.error = "the APK's base resources are not a readable zip";
    return report;
  }
  std::error_code error;
  for (const auto& name : archive->names()) {
    auto relative = inside(name);
    if (!relative) {
      continue;
    }
    auto file = target / *relative;
    if (!name.empty() && name.back() == '/') {
      std::filesystem::create_directories(file, error);
      continue;
    }
    auto bytes = archive->read(name);
    if (!bytes) {
      report.error = "could not read " + name + " from the base resources";
      return report;
    }
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(
                  bytes->data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
              static_cast<std::streamsize>(bytes->size()));
    if (!out) {
      report.error = "could not write " + file.string();
      return report;
    }
    ++report.files;
  }
  std::ofstream(have, std::ios::binary) << want;
  report.unpacked = true;
  return report;
}

}  // namespace rr3::gamefiles
