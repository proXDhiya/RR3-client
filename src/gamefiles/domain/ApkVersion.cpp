#include "gamefiles/domain/ApkVersion.h"

#include <array>
#include <charconv>

namespace rr3::gamefiles {
namespace {

constexpr int kMaxPart = 9999;

}  // namespace

std::optional<ApkVersion> ApkVersion::parse(std::string_view text) {
  std::array<int, 3> parts{};
  const char* at = text.data();
  const char* end = text.data() + text.size();
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      if (at == end || *at != '.') {
        return std::nullopt;
      }
      ++at;
    }
    auto [next, error] = std::from_chars(at, end, parts.at(i));
    if (error != std::errc() || next == at || parts.at(i) < 0 || parts.at(i) > kMaxPart) {
      return std::nullopt;
    }
    at = next;
  }
  if (at != end) {
    return std::nullopt;
  }
  return ApkVersion(parts[0], parts[1], parts[2]);
}

std::string ApkVersion::text() const {
  return std::to_string(major_) + "." + std::to_string(minor_) + "." + std::to_string(patch_);
}

}  // namespace rr3::gamefiles
