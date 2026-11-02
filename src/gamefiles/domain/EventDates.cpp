#include "gamefiles/domain/EventDates.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>

namespace rr3::gamefiles {
namespace {

constexpr std::int64_t kDay = 86400;
constexpr std::int64_t kKeepOpenDays = 3650;
constexpr std::int64_t kResultsDays = 180;  // rewards and results stay a while after a round ends

template <typename T>
T get(const Bytes& b, std::size_t at) {
  if (at + sizeof(T) > b.size()) throw std::out_of_range("past the end");
  T v{};
  std::memcpy(&v, b.data() + at, sizeof(T));
  return v;
}
template <typename T>
void put(Bytes& b, std::size_t at, T v) {
  if (at + sizeof(T) > b.size()) throw std::out_of_range("past the end");
  std::memcpy(b.data() + at, &v, sizeof(T));
}

// a FlatBuffer table read without its schema: a field is the place of its bytes
struct Table {
  const Bytes* b;
  std::size_t pos;
  std::size_t vtable;
  std::size_t fields;
  Table(const Bytes& buf, std::size_t p) : b(&buf), pos(p) {
    vtable = p - static_cast<std::size_t>(get<std::int32_t>(buf, p));
    fields = (get<std::uint16_t>(buf, vtable) - 4U) / 2U;
  }
  std::optional<std::size_t> offset(std::size_t i) const {
    if (i >= fields) return std::nullopt;
    auto o = get<std::uint16_t>(*b, vtable + 4 + std::size_t{2} * i);
    if (o == 0) return std::nullopt;
    return pos + o;
  }
  std::optional<std::size_t> ref(std::size_t i) const {
    auto p = offset(i);
    if (!p) return std::nullopt;
    return *p + get<std::uint32_t>(*b, *p);
  }
  std::string string(std::size_t i) const {
    auto r = ref(i);
    if (!r) return {};
    auto n = get<std::uint32_t>(*b, *r);
    if (*r + 4 + n > b->size()) return {};
    return {b->begin() + static_cast<std::ptrdiff_t>(*r + 4), b->begin() + static_cast<std::ptrdiff_t>(*r + 4 + n)};
  }
  std::vector<Table> tables(std::size_t i) const {
    std::vector<Table> out;
    auto r = ref(i);
    if (!r) return out;
    auto n = get<std::uint32_t>(*b, *r);
    for (std::uint32_t k = 0; k < n; ++k) {
      auto e = *r + 4 + std::size_t{4} * k;
      out.emplace_back(*b, e + get<std::uint32_t>(*b, e));
    }
    return out;
  }
};

bool isTable(const Bytes& b, std::size_t pos) {
  try {
    if (pos % 4 != 0 || pos == 0 || pos + 4 >= b.size()) return false;
    auto vt = static_cast<std::int64_t>(pos) - get<std::int32_t>(b, pos);
    if (vt < 0 || static_cast<std::size_t>(vt) + 4 >= b.size() || vt % 2 != 0) return false;
    auto vlen = get<std::uint16_t>(b, static_cast<std::size_t>(vt));
    auto tlen = get<std::uint16_t>(b, static_cast<std::size_t>(vt) + 2);
    if (vlen < 4 || vlen % 2 != 0 || vlen > 512 || tlen < 4 || tlen > 4096) return false;
    for (std::size_t k = 0; k < (vlen - 4U) / 2U; ++k) {
      auto o = get<std::uint16_t>(b, static_cast<std::size_t>(vt) + 4 + 2 * k);
      if (o != 0 && o >= tlen) return false;
    }
    return true;
  } catch (const std::out_of_range&) {
    return false;
  }
}

struct Round {
  RoundDates dates;
  std::optional<std::size_t> startAt, daysAt, expiryAt;
};

std::vector<Round> rounds(const Bytes& b) {
  std::vector<Round> out;
  Table root(b, get<std::uint32_t>(b, 0));
  for (const auto& season : root.tables(0)) {
    auto list = season.ref(6);
    if (!list || get<std::uint32_t>(b, *list) == 0) continue;
    auto first = *list + 4 + get<std::uint32_t>(b, *list + 4);
    if (!isTable(b, first)) continue;
    int number = 0;
    for (const auto& r : season.tables(6)) {
      Round round;
      round.dates.season = season.string(0);
      round.dates.year = season.string(4);
      round.dates.number = ++number;
      round.startAt = r.offset(4);
      round.daysAt = r.offset(5);
      round.expiryAt = r.offset(9);
      round.dates.id = r.string(0);
      round.dates.start = round.startAt ? static_cast<std::int64_t>(get<std::uint64_t>(b, *round.startAt)) : 0;
      round.dates.days = round.daysAt ? get<std::uint32_t>(b, *round.daysAt) / static_cast<double>(kDay) : 0;
      round.dates.expiry = round.expiryAt ? get<std::uint32_t>(b, *round.expiryAt) : 0;
      out.push_back(round);
    }
  }
  return out;
}

}  // namespace

std::vector<RoundDates> championshipRounds(const Bytes& championships) {
  std::vector<RoundDates> out;
  for (const auto& r : rounds(championships)) out.push_back(r.dates);
  return out;
}

std::vector<std::string> moveRounds(Bytes& b, const std::map<std::string, Window>& schedule, std::int64_t now) {
  std::vector<std::string> moved;
  auto open = static_cast<std::uint32_t>(now + kKeepOpenDays * kDay);
  for (const auto& r : rounds(b)) {
    if (r.expiryAt && r.dates.expiry < now + kKeepOpenDays * kDay / 2) put<std::uint32_t>(b, *r.expiryAt, open);
    auto found = schedule.find(r.dates.id);
    if (found == schedule.end() || !r.startAt || !r.daysAt) continue;
    const auto& w = found->second;
    put<std::uint64_t>(b, *r.startAt, static_cast<std::uint64_t>(w.start));
    put<std::uint32_t>(b, *r.daysAt, static_cast<std::uint32_t>(w.end - w.start));
    if (r.expiryAt) {
      put<std::uint32_t>(b, *r.expiryAt,
                         static_cast<std::uint32_t>(std::max(w.end + kResultsDays * kDay, now + kKeepOpenDays * kDay)));
    }
    moved.push_back(r.dates.id);
  }
  return moved;
}

std::vector<SeriesDates> limitedSeries(const Bytes& b) {
  // the count before the first record, found from the first record's asset folder
  const std::string key = std::string("\x13\x00\x00\x00", 4) + "limited_time_series";
  auto parse = [&b](std::size_t at) {
    std::vector<SeriesDates> out;
    auto n = get<std::uint32_t>(b, at);
    std::size_t i = at + 4;
    auto u32 = [&b, &i] {
      auto v = get<std::uint32_t>(b, i);
      i += 4;
      return v;
    };
    auto text = [&b, &i, &u32] {
      auto size = u32();
      if (size > 4096) throw std::out_of_range("bad string");
      i += size;
      if (i > b.size()) throw std::out_of_range("past the end");
    };
    for (std::uint32_t k = 0; k < n; ++k) {
      SeriesDates s{};
      s.at = i;
      s.stream = u32();
      s.kind = u32();
      s.start = u32();
      s.end = u32();
      i += 1;
      u32();
      text();
      text();
      text();
      u32();
      i += 3;
      for (int t = 0; t < 6; ++t) text();
      out.push_back(s);
    }
    return out;
  };
  auto it = std::search(b.begin(), b.end(), key.begin(), key.end());
  while (it != b.end()) {
    auto pos = static_cast<std::size_t>(it - b.begin());
    if (pos >= 25) {
      auto start = pos - 25;
      try {
        auto n = get<std::uint32_t>(b, start);
        if (n > 0 && n < 5000) return parse(start);
      } catch (const std::out_of_range&) {
        // not a record count here: the next match
        it = std::search(it + 1, b.end(), key.begin(), key.end());
        continue;
      }
    }
    it = std::search(it + 1, b.end(), key.begin(), key.end());
  }
  return {};
}

std::vector<std::uint32_t> moveSeries(Bytes& b, const std::map<std::uint32_t, Window>& schedule) {
  std::vector<std::uint32_t> moved;
  for (const auto& s : limitedSeries(b)) {
    auto found = schedule.find(s.stream);
    if (found == schedule.end()) continue;
    put<std::uint32_t>(b, s.at + 8, static_cast<std::uint32_t>(found->second.start));
    put<std::uint32_t>(b, s.at + 12, static_cast<std::uint32_t>(found->second.end));
    moved.push_back(s.stream);
  }
  return moved;
}

}  // namespace rr3::gamefiles
