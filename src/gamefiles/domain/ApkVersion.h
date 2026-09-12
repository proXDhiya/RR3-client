// The version of the game's APK, such as 14.0.1: the server serves each version under its own path.
#pragma once

#include <compare>
#include <optional>
#include <string>
#include <string_view>

namespace rr3::gamefiles {

class ApkVersion {
 public:
  // The version in "major.minor.patch" form, or nothing when the text is not one.
  static std::optional<ApkVersion> parse(std::string_view text);

  std::string text() const;
  // NOLINTNEXTLINE(modernize-use-nullptr): clang-tidy 14 misreads a defaulted <=>
  auto operator<=>(const ApkVersion&) const = default;

 private:
  ApkVersion(int major, int minor, int patch) : major_(major), minor_(minor), patch_(patch) {}
  int major_;
  int minor_;
  int patch_;
};

}  // namespace rr3::gamefiles
