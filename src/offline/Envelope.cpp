#include "offline/Envelope.h"

#include <zlib.h>

#include <cstring>

namespace rr3::offline {
namespace {

constexpr std::size_t kHeader = 8;

void put32(Bytes& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8U * static_cast<unsigned>(i))));
}
std::uint32_t get32(std::span<const std::uint8_t> d, std::size_t at) {
  std::uint32_t v = 0;
  for (std::size_t i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(d[at + i]) << (8U * i);
  return v;
}

Bytes xorWith(std::span<const std::uint8_t> data, std::uint8_t key) {
  Bytes out(data.size());
  for (std::size_t i = 0; i < data.size(); ++i) {
    out[i] = data[i] ^ key;
    key = static_cast<std::uint8_t>(key + 3);
  }
  return out;
}

Bytes layer(std::uint32_t mode, const Bytes& body) {
  Bytes out;
  out.reserve(body.size() + kHeader);
  put32(out, static_cast<std::uint32_t>(checksum(body)));
  put32(out, mode);
  out.insert(out.end(), body.begin(), body.end());
  return out;
}

bool isLayer(std::span<const std::uint8_t> m) {
  if (m.size() < kHeader) return false;
  auto mode = get32(m, 4);
  return mode <= 2 && static_cast<std::int32_t>(get32(m, 0)) == checksum(m.subspan(kHeader));
}

}  // namespace

std::int32_t checksum(std::span<const std::uint8_t> data) {
  std::uint32_t total = 0;
  auto n = data.size();
  auto s = [&data](std::size_t i) { return static_cast<std::int64_t>(static_cast<std::int8_t>(data[i])); };
  for (std::size_t i = 0; i < n; i += 4) {
    std::int64_t v = s(i);
    if (i + 1 < n) v *= s(i + 1);
    if (i + 2 < n) v *= s(i + 2);
    if (i + 3 < n && s(i + 3) != 0) v /= s(i + 3);  // C division: toward zero
    total += static_cast<std::uint32_t>(v);
  }
  return static_cast<std::int32_t>(total);
}

std::optional<Bytes> unwrap(std::span<const std::uint8_t> message) {
  Bytes current(message.begin(), message.end());
  for (int depth = 0; depth < 8; ++depth) {
    if (current.size() < kHeader) return std::nullopt;
    std::span<const std::uint8_t> m(current);
    auto sum = static_cast<std::int32_t>(get32(m, 0));
    auto mode = get32(m, 4);
    auto body = m.subspan(kHeader);
    if (checksum(body) != sum) return std::nullopt;
    if (mode == 0) return Bytes(body.begin(), body.end());
    if (mode == 1) {
      if (body.size() < 4) return std::nullopt;
      uLongf length = get32(body, 0);
      Bytes plain(length);
      if (uncompress(plain.data(), &length, body.data() + 4, static_cast<uLong>(body.size() - 4)) != Z_OK ||
          length != plain.size()) {
        return std::nullopt;
      }
      if (!isLayer(plain)) return plain;
      current = std::move(plain);
    } else if (mode == 2) {
      if (body.empty()) return std::nullopt;
      current = xorWith(body.subspan(1), body[0]);
    } else {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

Bytes wrap(std::span<const std::uint8_t> payload, std::uint8_t key) {
  uLongf size = compressBound(static_cast<uLong>(payload.size()));
  Bytes packed(size);
  compress2(packed.data(), &size, payload.data(), static_cast<uLong>(payload.size()), Z_BEST_COMPRESSION);
  packed.resize(size);
  Bytes inner;
  put32(inner, static_cast<std::uint32_t>(payload.size()));
  inner.insert(inner.end(), packed.begin(), packed.end());
  auto zipped = layer(1, inner);
  Bytes outer{key};
  auto hidden = xorWith(zipped, key);
  outer.insert(outer.end(), hidden.begin(), hidden.end());
  return layer(2, outer);
}

}  // namespace rr3::offline
