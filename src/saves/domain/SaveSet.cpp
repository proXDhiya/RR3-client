#include "saves/domain/SaveSet.h"

#include <zlib.h>

#include <array>
#include <cstring>

namespace rr3::saves {
namespace {

constexpr std::array<char, 4> kMagic{'R', 'R', '3', 'S'};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeader = 12;  // magic, version, unpacked size
constexpr std::uint32_t kLargest = 256U << 20U;

void put32(Bytes& out, std::uint32_t v) {
  for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8U * i)));
}
std::optional<std::uint32_t> get32(const Bytes& in, std::size_t& at) {
  if (at + 4 > in.size()) return std::nullopt;
  std::uint32_t v = 0;
  for (std::size_t i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(in[at + i]) << (8U * i);
  at += 4;
  return v;
}

bool startsWith(const std::string& s, const std::string& prefix) { return s.starts_with(prefix); }
bool endsWith(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

bool isProgress(const std::string& path) {
  if (path.find("..") != std::string::npos || startsWith(path, "/")) return false;
  if (startsWith(path, "internal/")) return true;
  if (startsWith(path, "overlay/doc/")) return true;
  const std::string depot = "overlay/.depot/";
  if (!startsWith(path, depot)) return false;
  auto rest = path.substr(depot.size());
  auto slash = rest.find('/');
  if (slash == std::string::npos) {
    for (const char* prefix : {"character.2.dat", "UDSF.2.dat", "spr.bin", "TempSaveGame"}) {
      if (startsWith(rest, prefix)) return true;
    }
    return endsWith(rest, ".2.dat.bak");
  }
  auto folder = rest.substr(0, slash);
  auto inside = rest.substr(slash + 1);
  if (folder == "CC_Data") {
    return !inside.empty() && inside.find('/') == std::string::npos &&
           inside.find_first_not_of("0123456789") == std::string::npos;
  }
  if (folder == "customisation") {
    return startsWith(inside, "friends/") || startsWith(inside, "textures/") || startsWith(inside, "random_temp");
  }
  return false;
}

Bytes pack(const Files& files) {
  Bytes plain;
  put32(plain, static_cast<std::uint32_t>(files.size()));
  for (const auto& [path, content] : files) {
    put32(plain, static_cast<std::uint32_t>(path.size()));
    plain.insert(plain.end(), path.begin(), path.end());
    put32(plain, static_cast<std::uint32_t>(content.size()));
    plain.insert(plain.end(), content.begin(), content.end());
  }
  uLongf size = compressBound(static_cast<uLong>(plain.size()));
  Bytes packed(size);
  compress2(packed.data(), &size, plain.data(), static_cast<uLong>(plain.size()), Z_BEST_COMPRESSION);
  packed.resize(size);
  Bytes out(kMagic.begin(), kMagic.end());
  put32(out, kVersion);
  put32(out, static_cast<std::uint32_t>(plain.size()));
  out.insert(out.end(), packed.begin(), packed.end());
  return out;
}

std::optional<Files> unpack(const Bytes& block) {
  if (block.size() < kHeader || std::memcmp(block.data(), kMagic.data(), kMagic.size()) != 0) return std::nullopt;
  std::size_t at = kMagic.size();
  auto version = get32(block, at);
  auto size = get32(block, at);
  if (!version || *version != kVersion || !size || *size > kLargest) return std::nullopt;
  Bytes plain(*size);
  uLongf length = *size;
  if (uncompress(plain.data(), &length, block.data() + kHeader, static_cast<uLong>(block.size() - kHeader)) != Z_OK ||
      length != *size) {
    return std::nullopt;
  }
  std::size_t p = 0;
  auto count = get32(plain, p);
  if (!count) return std::nullopt;
  Files files;
  for (std::uint32_t i = 0; i < *count; ++i) {
    auto pathSize = get32(plain, p);
    if (!pathSize || p + *pathSize > plain.size()) return std::nullopt;
    std::string path(plain.begin() + static_cast<std::ptrdiff_t>(p), plain.begin() + static_cast<std::ptrdiff_t>(p + *pathSize));
    p += *pathSize;
    auto contentSize = get32(plain, p);
    if (!contentSize || p + *contentSize > plain.size()) return std::nullopt;
    if (!isProgress(path)) return std::nullopt;  // never write outside the progress files
    files[path] = Bytes(plain.begin() + static_cast<std::ptrdiff_t>(p),
                        plain.begin() + static_cast<std::ptrdiff_t>(p + *contentSize));
    p += *contentSize;
  }
  return files;
}

}  // namespace rr3::saves
