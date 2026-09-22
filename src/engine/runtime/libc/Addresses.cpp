// IPv4 and IPv6 addresses as text and as bytes: inet_pton, inet_ntop, inet_addr. Pure computation:
// connections themselves belong to the server bridge.
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr std::int32_t kInet = 2;                 // AF_INET
constexpr std::int32_t kInet6 = 10;               // AF_INET6
constexpr std::uint64_t kNoAddress = 0xFFFFFFFF;  // INADDR_NONE

std::optional<std::array<std::uint8_t, 4>> parse4(const char* text) {
  std::array<std::uint8_t, 4> out{};
  const char* p = text;
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (*p < '0' || *p > '9') return std::nullopt;
    unsigned value = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
      value = value * 10 + static_cast<unsigned>(*p++ - '0');
      if (++digits > 3 || value > 255)
        return std::nullopt;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    }
    out.at(i) = static_cast<std::uint8_t>(value);
    if (i + 1 < out.size()) {
      if (*p++ != '.') return std::nullopt;
    }
  }
  return *p == '\0' ? std::optional(out) : std::nullopt;
}

std::optional<std::array<std::uint8_t, 16>> parse6(const std::string& text) {
  std::array<std::uint16_t, 8> groups{};
  std::size_t count = 0;
  std::optional<std::size_t> gap;
  std::size_t i = 0;
  if (text.starts_with("::")) {
    gap = 0;
    i = 2;
  }
  while (i < text.size()) {
    if (count == groups.size()) return std::nullopt;
    std::size_t end = i;
    while (end < text.size() && std::isxdigit(static_cast<unsigned char>(text[end])) != 0) ++end;
    if (end == i || end - i > 4) return std::nullopt;
    groups.at(count++) =
        static_cast<std::uint16_t>(std::stoul(text.substr(i, end - i), nullptr, 16));
    i = end;
    if (i == text.size()) break;
    if (text[i] != ':') return std::nullopt;
    if (i + 1 < text.size() && text[i + 1] == ':') {
      if (gap) return std::nullopt;
      gap = count;
      i += 2;
    } else {
      ++i;
      if (i == text.size()) return std::nullopt;
    }
  }
  if (!gap && count != groups.size()) return std::nullopt;
  std::array<std::uint16_t, 8> full{};
  std::size_t tail = gap ? count - *gap : 0;
  for (std::size_t g = 0; g < count; ++g) {
    std::size_t at = gap && g >= *gap ? groups.size() - tail + (g - *gap) : g;
    full.at(at) = groups.at(g);
  }
  std::array<std::uint8_t, 16> out{};
  for (std::size_t g = 0; g < full.size(); ++g) {
    out.at(2 * g) = static_cast<std::uint8_t>(full.at(g) >> 8U);
    out.at(2 * g + 1) = static_cast<std::uint8_t>(full.at(g) & 0xFFU);
  }
  return out;
}

}  // namespace

void installAddresses(Runtime& r) {
  r.function("inet_pton", [](Call& c) {
    if (c.i32(0) == kInet) {
      auto address = parse4(c.text(1));
      if (address) std::memcpy(c.pointer<void>(2), address->data(), address->size());
      c.returns(std::uint64_t{address.has_value()});
      return;
    }
    if (c.i32(0) == kInet6) {
      auto address = parse6(c.text(1));
      if (address) std::memcpy(c.pointer<void>(2), address->data(), address->size());
      c.returns(std::uint64_t{address.has_value()});
      return;
    }
    errno = EAFNOSUPPORT;
    c.returns(static_cast<std::uint64_t>(-1));
  });
  r.function("inet_addr", [](Call& c) {
    auto address = parse4(c.text(0));
    std::uint32_t value = 0;
    if (address) std::memcpy(&value, address->data(), sizeof(value));
    c.returns(address ? std::uint64_t{value} : kNoAddress);
  });
  // inet_ntop(family, source, destination, size): text, or NULL with ENOSPC
  r.function("inet_ntop", [](Call& c) {
    std::array<char, 48> text{};
    const auto* b = c.pointer<const std::uint8_t>(1);
    if (c.i32(0) == kInet) {
      (void)std::snprintf(text.data(), text.size(), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    } else if (c.i32(0) == kInet6) {
      std::string out;
      for (int g = 0; g < 8; ++g) {  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
        std::array<char, 8> piece{};
        (void)std::snprintf(piece.data(), piece.size(), g == 0 ? "%x" : ":%x",
                            (b[std::size_t{2} * g] << 8U) | b[std::size_t{2} * g + 1]);
        out += piece.data();
      }
      std::strncpy(text.data(), out.c_str(), text.size() - 1);
    } else {
      errno = EAFNOSUPPORT;
      c.returns(std::uint64_t{0});
      return;
    }
    auto length = std::strlen(text.data());
    if (length + 1 > c.u64(3)) {
      errno = ENOSPC;
      c.returns(std::uint64_t{0});
      return;
    }
    std::memcpy(c.pointer<char>(2), text.data(), length + 1);
    c.returns(c.u64(2));
  });
  r.function("if_nametoindex", [](Call& c) { c.returns(std::uint64_t{0}); });
}

}  // namespace rr3::engine::libc
