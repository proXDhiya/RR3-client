#include "gamefiles/infrastructure/GameCipher.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace rr3::gamefiles {
namespace {

constexpr std::uint64_t kKey = 0xCFE743E8B1B335A5ULL;  // mov/movk immediate of EncryptedXMLWriter
// read-only addresses of the 16 pieces of the starting permutation, in the order the constructor stores them
constexpr std::array<std::uint64_t, 16> kPieces{0x38B600, 0x38BCB0, 0x3884D0, 0x38B610, 0x38BE50, 0x38BAD0,
                                                0x389A70, 0x3882D0, 0x38AAB0, 0x38A860, 0x38A3A0, 0x38A870,
                                                0x389A80, 0x389A90, 0x388060, 0x388810};
constexpr std::uint32_t kDrop = 133;

template <typename T>
T at(const std::vector<std::uint8_t>& d, std::size_t offset) {
  T v{};
  if (offset + sizeof(T) <= d.size()) std::memcpy(&v, d.data() + offset, sizeof(T));
  return v;
}

// the bytes at a virtual address, through the library's loadable segments
bool read(const std::vector<std::uint8_t>& elf, std::uint64_t address, std::uint8_t* out, std::size_t n) {
  constexpr std::uint32_t kLoad = 1;
  auto headers = at<std::uint64_t>(elf, 0x20);
  auto size = at<std::uint16_t>(elf, 0x36);
  auto count = at<std::uint16_t>(elf, 0x38);
  for (std::uint16_t k = 0; k < count; ++k) {
    auto h = headers + static_cast<std::uint64_t>(k) * size;
    if (at<std::uint32_t>(elf, h) != kLoad) continue;
    auto offset = at<std::uint64_t>(elf, h + 0x08);
    auto vaddr = at<std::uint64_t>(elf, h + 0x10);
    auto filesz = at<std::uint64_t>(elf, h + 0x20);
    if (address >= vaddr && address + n <= vaddr + filesz && offset + (address - vaddr) + n <= elf.size()) {
      std::memcpy(out, elf.data() + offset + (address - vaddr), n);
      return true;
    }
  }
  return false;
}

}  // namespace

std::optional<GameCipher> GameCipher::fromLibrary(const std::vector<std::uint8_t>& library, std::string& why) {
  std::vector<std::uint8_t> s(256);
  for (std::size_t p = 0; p < kPieces.size(); ++p) {
    if (!read(library, kPieces.at(p), s.data() + p * 16, 16)) {
      why = "the game library has no cipher at the expected place";
      return std::nullopt;
    }
  }
  auto sorted = s;
  std::sort(sorted.begin(), sorted.end());
  for (std::size_t k = 0; k < sorted.size(); ++k) {
    if (sorted[k] != k) {
      why = "unexpected game library: the starting permutation is not where it was expected";
      return std::nullopt;
    }
  }
  std::array<std::uint8_t, 8> key{};
  std::memcpy(key.data(), &kKey, key.size());
  std::uint32_t j = 0;
  for (std::uint32_t i = 0; i < 256; ++i) {
    j = (j + s[i] + key.at(i % 8)) & 255U;
    std::swap(s[i], s[j]);
  }
  j = 0;
  for (std::uint32_t i = 1; i <= kDrop; ++i) {
    j = (j + s[i]) & 255U;
    std::swap(s[i], s[j]);
  }
  GameCipher cipher;
  cipher.i_ = kDrop;
  cipher.j_ = j;
  cipher.state_ = std::move(s);
  return cipher;
}

std::vector<std::uint8_t> GameCipher::apply(const std::vector<std::uint8_t>& data) const {
  auto s = state_;
  auto i = i_;
  auto j = j_;
  std::vector<std::uint8_t> out(data.size());
  for (std::size_t k = 0; k < data.size(); ++k) {
    i = (i + 1) & 255U;
    j = (j + s[i]) & 255U;
    std::swap(s[i], s[j]);
    out[k] = data[k] ^ s[(s[i] + s[j]) & 255U];
  }
  return out;
}

}  // namespace rr3::gamefiles
