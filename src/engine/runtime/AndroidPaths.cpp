#include "engine/runtime/AndroidPaths.h"

#include <array>

namespace rr3::engine {
namespace {

// the part of a guest path below a prefix, or nothing when it is not below it
std::optional<std::filesystem::path> below(std::string_view path, std::string_view prefix) {
  if (path.substr(0, prefix.size()) != prefix) {
    return std::nullopt;
  }
  auto rest = path.substr(prefix.size());
  if (!rest.empty() && rest.front() != '/') {
    return std::nullopt;
  }
  auto relative = std::filesystem::path(std::string(rest)).relative_path().lexically_normal();
  // ".." that climbs above the folder, once normalized, starts the path
  if (!relative.empty() && *relative.begin() == "..") {
    return std::nullopt;
  }
  return relative.string() == "." ? std::filesystem::path() : relative;
}

std::string prefix(std::string_view folder) {
  return std::string(folder) + std::string(AndroidPaths::kPackage);
}

}  // namespace

bool AndroidPaths::isAncestor(std::string_view guest) const {
  std::string path(guest);
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  if (path.empty() || path.front() != '/') return false;
  for (const auto& root : {prefix("/data/data/"), prefix("/data/user/0/"), prefix("/data/app/"),
                           prefix("/storage/emulated/0/Android/data/") + "/files",
                           prefix("/sdcard/Android/data/") + "/files",
                           prefix("/mnt/sdcard/Android/data/") + "/files"}) {
    if (path == "/" || (root.size() > path.size() && root.compare(0, path.size(), path) == 0 &&
                        root[path.size()] == '/')) {
      return true;
    }
  }
  return false;
}

std::optional<std::filesystem::path> AndroidPaths::host(std::string_view guest,
                                                        bool forWriting) const {
  if (guest == prefix("/data/app/") + "/base.apk") {
    return forWriting || folders_.apk.empty() ? std::nullopt : std::optional(folders_.apk);
  }
  for (const auto& internal : {prefix("/data/data/"), prefix("/data/user/0/")}) {
    if (auto relative = below(guest, internal)) {
      return folders_.profile / "internal" / *relative;
    }
  }
  const std::array<std::string, 3> externals = {
      prefix("/storage/emulated/0/Android/data/") + "/files",
      prefix("/sdcard/Android/data/") + "/files", prefix("/mnt/sdcard/Android/data/") + "/files"};
  for (const auto& external : externals) {
    if (auto relative = below(guest, external)) {
      auto overlay = folders_.profile / "overlay" / *relative;
      std::error_code error;
      if (forWriting || std::filesystem::exists(overlay, error)) {
        return overlay;
      }
      return folders_.gameData / *relative;
    }
  }
  return std::nullopt;
}

}  // namespace rr3::engine
