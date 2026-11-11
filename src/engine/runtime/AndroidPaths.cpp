#include "engine/runtime/AndroidPaths.h"

#include <array>
#include <utility>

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

std::string AndroidPaths::canonical(std::string_view guest) {
  std::string path(guest);
  if (path.empty()) {
    return path;
  }
  if (path.front() != '/') {
    path = prefix("/data/data/") + "/" + path;
  }
  for (const auto& [alias, plain] :
       {std::pair<std::string, std::string>{"/sdcard", "/storage/emulated/0"},
        {"/storage/self/primary", "/storage/emulated/0"},
        {"/data/user/0", "/data/data"}}) {
    if (path.compare(0, alias.size(), alias) == 0 &&
        (path.size() == alias.size() || path[alias.size()] == '/')) {
      path = plain + path.substr(alias.size());
      break;
    }
  }
  auto folded = std::filesystem::path(path).lexically_normal().generic_string();
  while (folded.size() > 1 && folded.back() == '/') folded.pop_back();
  return folded;
}

std::optional<std::filesystem::path> AndroidPaths::host(std::string_view original,
                                                        bool forWriting) const {
  if (original.empty()) {
    return std::nullopt;
  }
  // a device file the game reads as on any Linux system
  for (const char* device :
       {"/dev/urandom", "/dev/random", "/dev/null", "/proc/cpuinfo", "/proc/meminfo"}) {
    if (original == device) {
      return std::filesystem::path(device);
    }
  }
  auto canonicalPath = canonical(original);
  std::string_view guest = canonicalPath;
  // the graphics profile chosen in the launcher, in place of the one the game picks
  constexpr std::string_view kHighProfile = "/eds/AndroidHigh.plist";
  std::string swapped;
  if (!folders_.quality.empty() && guest.size() >= kHighProfile.size() &&
      guest.substr(guest.size() - kHighProfile.size()) == kHighProfile) {
    swapped = std::string(guest.substr(0, guest.size() - kHighProfile.size())) + "/eds/" +
              folders_.quality + ".plist";
    guest = swapped;
  }
  if (guest == prefix("/data/app/") + "/base.apk") {
    return forWriting || folders_.apk.empty() ? std::nullopt : std::optional(folders_.apk);
  }
  for (const auto& internal : {prefix("/data/data/")}) {
    if (auto relative = below(guest, internal)) {
      return folders_.profile / "internal" / *relative;
    }
  }
  if (auto relative = external(guest)) {
    auto overlay = folders_.profile / "overlay" / *relative;
    std::error_code error;
    if (forWriting || std::filesystem::is_regular_file(overlay, error) || isPlayerFile(*relative)) {
      return overlay;
    }
    auto shared = folders_.gameData / *relative;
    if (std::filesystem::exists(shared, error) || !std::filesystem::exists(overlay, error)) {
      return shared;
    }
    return overlay;  // a folder the game made in its own overlay
  }
  return std::nullopt;
}

std::optional<std::filesystem::path> AndroidPaths::external(std::string_view guest) const {
  for (const auto& root :
       {prefix("/storage/emulated/0/Android/data/") + "/files",
        prefix("/sdcard/Android/data/") + "/files", prefix("/mnt/sdcard/Android/data/") + "/files"}) {
    if (auto relative = below(guest, root)) {
      return relative;
    }
  }
  return std::nullopt;
}

bool AndroidPaths::isPlayerFile(const std::filesystem::path& relative) const {
  return folders_.isPlayerFile && !relative.empty() &&
         folders_.isPlayerFile("overlay/" + relative.generic_string());
}

std::vector<std::filesystem::path> AndroidPaths::listedFrom(std::string_view guest) const {
  auto relative = external(canonical(guest));
  if (!relative) {
    auto one = host(guest, false);
    return one ? std::vector{*one} : std::vector<std::filesystem::path>{};
  }
  std::vector<std::filesystem::path> folders;
  std::error_code error;
  for (const auto& folder : {folders_.profile / "overlay" / *relative, folders_.gameData / *relative}) {
    if (std::filesystem::is_directory(folder, error)) {
      folders.push_back(folder);
    }
  }
  return folders;
}

bool AndroidPaths::hiddenFromGameData(std::string_view guestFolder, const std::string& name) const {
  auto relative = external(canonical(guestFolder));
  return relative && isPlayerFile(*relative / name);
}

}  // namespace rr3::engine
