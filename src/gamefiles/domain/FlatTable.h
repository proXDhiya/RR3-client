// The game's FlatBuffers read without their schema: a field is only the place of its bytes, read as
// the caller expects (a number, an offset to a table, a string, a list).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace rr3::gamefiles {

using Bytes = std::vector<std::uint8_t>;

template <typename T>
T getAt(const Bytes& b, std::size_t at) {
  if (at + sizeof(T) > b.size()) throw std::out_of_range("past the end");
  T v{};
  std::memcpy(&v, b.data() + at, sizeof(T));
  return v;
}

template <typename T>
void putAt(Bytes& b, std::size_t at, T v) {
  if (at + sizeof(T) > b.size()) throw std::out_of_range("past the end");
  std::memcpy(b.data() + at, &v, sizeof(T));
}

struct FlatTable {
  const Bytes* b;
  std::size_t pos;
  std::size_t vtable;
  std::size_t fields;
  std::size_t size;  // bytes of the table itself

  FlatTable(const Bytes& buf, std::size_t p) : b(&buf), pos(p) {
    vtable = static_cast<std::size_t>(static_cast<std::int64_t>(p) - getAt<std::int32_t>(buf, p));
    fields = (getAt<std::uint16_t>(buf, vtable) - 4U) / 2U;
    size = getAt<std::uint16_t>(buf, vtable + 2);
  }
  static FlatTable root(const Bytes& buf) { return {buf, getAt<std::uint32_t>(buf, 0)}; }

  std::optional<std::size_t> offset(std::size_t i) const {
    if (i >= fields) return std::nullopt;
    auto o = getAt<std::uint16_t>(*b, vtable + 4 + std::size_t{2} * i);
    if (o == 0) return std::nullopt;
    return pos + o;
  }
  std::vector<std::size_t> stored() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < fields; ++i) {
      if (offset(i)) out.push_back(i);
    }
    return out;
  }
  std::optional<std::size_t> ref(std::size_t i) const {
    auto p = offset(i);
    if (!p) return std::nullopt;
    return *p + getAt<std::uint32_t>(*b, *p);
  }
  FlatTable table(std::size_t i) const {
    auto r = ref(i);
    if (!r) throw std::out_of_range("no table there");
    return {*b, *r};
  }
  std::string string(std::size_t i) const {
    auto r = ref(i);
    if (!r) return {};
    auto n = getAt<std::uint32_t>(*b, *r);
    if (*r + 4 + n > b->size()) return {};
    return {b->begin() + static_cast<std::ptrdiff_t>(*r + 4),
            b->begin() + static_cast<std::ptrdiff_t>(*r + 4 + n)};
  }
  std::vector<FlatTable> tables(std::size_t i) const {
    std::vector<FlatTable> out;
    auto r = ref(i);
    if (!r) return out;
    auto n = getAt<std::uint32_t>(*b, *r);
    for (std::uint32_t k = 0; k < n; ++k) {
      auto e = *r + 4 + std::size_t{4} * k;
      out.emplace_back(*b, e + getAt<std::uint32_t>(*b, e));
    }
    return out;
  }
};

// whether a table can start at pos (checks its vtable)
inline bool isFlatTable(const Bytes& b, std::size_t pos) {
  try {
    if (pos % 4 != 0 || pos == 0 || pos + 4 >= b.size()) return false;
    auto vt = static_cast<std::int64_t>(pos) - getAt<std::int32_t>(b, pos);
    if (vt < 0 || static_cast<std::size_t>(vt) + 4 >= b.size() || vt % 2 != 0) return false;
    auto vlen = getAt<std::uint16_t>(b, static_cast<std::size_t>(vt));
    auto tlen = getAt<std::uint16_t>(b, static_cast<std::size_t>(vt) + 2);
    if (vlen < 4 || vlen % 2 != 0 || vlen > 512 || tlen < 4 || tlen > 4096) return false;
    for (std::size_t k = 0; k < (vlen - 4U) / 2U; ++k) {
      auto o = getAt<std::uint16_t>(b, static_cast<std::size_t>(vt) + 4 + 2 * k);
      if (o != 0 && o >= tlen) return false;
    }
    return true;
  } catch (const std::out_of_range&) {
    return false;
  }
}

}  // namespace rr3::gamefiles
