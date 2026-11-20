#include "gamefiles/domain/EventDates.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>

namespace rr3::gamefiles {
namespace {

constexpr std::int64_t kKeepOpenDays = 3650;  // every round's expiry stays ten years ahead
constexpr std::int64_t kResultsDays = 180;    // rewards and results stay a while after a round ends
constexpr std::int64_t kHour = 3600;
constexpr std::int64_t kWeek = 7 * kDay;
constexpr std::int64_t kMonday = 1356912000;  // Monday 31 December 2012, 00:00 UTC
constexpr std::int64_t kRoundDays = 28;

double roundTo(double v, int digits) {
  const double scale = std::pow(10.0, digits);
  return std::round(v * scale) / scale;
}

std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
  auto q = a / b;
  return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

bool contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}
bool startsWith(const std::string& text, const std::string& part) { return text.starts_with(part); }

bool live(const Change& c, std::int64_t now) {
  return static_cast<double>(c.start) <= static_cast<double>(now) &&
         static_cast<double>(now) < static_cast<double>(c.start) + c.days * kDay;
}

// ---------------------------------------------------------------------------- championships
struct Round {
  RoundDates dates;
  std::optional<std::size_t> startAt, daysAt, expiryAt;
};

// the rounds of a season (field 6), when its list holds rounds
std::vector<FlatTable> roundsOf(const Bytes& b, const FlatTable& season) {
  auto list = season.ref(6);
  if (!list || getAt<std::uint32_t>(b, *list) == 0) return {};
  auto first = *list + 4 + getAt<std::uint32_t>(b, *list + 4);
  if (!isFlatTable(b, first)) return {};
  return season.tables(6);
}

std::vector<Round> rounds(const Bytes& b) {
  std::vector<Round> out;
  for (const auto& season : FlatTable::root(b).tables(0)) {
    int number = 0;
    for (const auto& r : roundsOf(b, season)) {
      Round round;
      round.dates.season = season.string(0);
      round.dates.year = season.string(4);
      round.dates.number = ++number;
      round.startAt = r.offset(4);
      round.daysAt = r.offset(5);
      round.expiryAt = r.offset(9);
      round.dates.id = r.string(0);
      round.dates.start =
          round.startAt ? static_cast<std::int64_t>(getAt<std::uint64_t>(b, *round.startAt)) : 0;
      round.dates.days =
          round.daysAt
              ? roundTo(getAt<std::uint32_t>(b, *round.daysAt) / static_cast<double>(kDay), 2)
              : 0;
      round.dates.expiry = round.expiryAt ? getAt<std::uint32_t>(b, *round.expiryAt) : 0;
      out.push_back(round);
    }
  }
  return out;
}

// Tables written in front of a FlatBuffer (after its 8 byte header), `shift` bytes in all: offsets
// only point forward, so a changed list cannot go at the end. Copies of the tables on the way down
// point to the new list, everything else is the game's own data moved down by the block's size.
class Front {
 public:
  Front(const Bytes& buf, std::size_t shift) : buf_(buf), shift_(shift) {}

  std::size_t here() const { return 8 + out_.size(); }
  void align(std::size_t like = 0, std::int64_t by = 4) {
    auto gap = [&] {
      auto d = (static_cast<std::int64_t>(here()) - static_cast<std::int64_t>(like)) % by;
      return d < 0 ? d + by : d;
    };
    while (gap() != 0) out_.push_back(0);
  }
  void mark(const std::string& name) { marks_[name] = here(); }
  // the offset at `at` (a place in the block) to a place of the game's data
  void point(std::size_t at, std::size_t oldTarget) {
    putAt<std::uint32_t>(out_, at - 8, static_cast<std::uint32_t>(oldTarget + shift_ - at));
  }
  // the offset at `at` to a mark set later
  void pointTo(std::size_t at, const std::string& name) { later_.emplace_back(at, name); }

  // a copy of table t; refs: its fields that are offsets; swap: fields that point to marks
  std::size_t table(const FlatTable& t, std::initializer_list<std::size_t> refs,
                    const std::map<std::size_t, std::string>& swap = {}) {
    align(t.pos, 8);
    auto pos = here();
    out_.insert(out_.end(), buf_.begin() + static_cast<std::ptrdiff_t>(t.pos),
                buf_.begin() + static_cast<std::ptrdiff_t>(t.pos + t.size));
    putAt<std::int32_t>(out_, pos - 8,
                        static_cast<std::int32_t>(static_cast<std::int64_t>(pos) -
                                                  static_cast<std::int64_t>(t.vtable + shift_)));
    for (auto i : refs) {
      auto p = t.offset(i);
      if (!p) continue;
      auto found = swap.find(i);
      if (found != swap.end()) {
        pointTo(pos + *p - t.pos, found->second);
      } else {
        point(pos + *p - t.pos, *p + getAt<std::uint32_t>(buf_, *p));
      }
    }
    return pos;
  }
  // a list of offsets: to places of the data, then to marks
  void vector(const std::vector<std::size_t>& oldTargets,
              const std::vector<std::string>& names = {}) {
    align();
    word(static_cast<std::uint32_t>(oldTargets.size() + names.size()));
    for (auto target : oldTargets) {
      word(0);
      point(here() - 4, target);
    }
    for (const auto& name : names) {
      word(0);
      pointTo(here() - 4, name);
    }
  }
  void string(const std::string& text) {
    align();
    word(static_cast<std::uint32_t>(text.size()));
    out_.insert(out_.end(), text.begin(), text.end());
    out_.push_back(0);
  }
  void word(std::uint32_t v) {
    out_.resize(out_.size() + 4);
    putAt<std::uint32_t>(out_, out_.size() - 4, v);
  }
  void putWord(std::size_t at, std::uint32_t v) { putAt<std::uint32_t>(out_, at - 8, v); }
  Bytes done() {
    align(0, 8);
    for (const auto& [at, name] : later_) {
      auto target = marks_.at(name);
      if (target <= at) throw std::logic_error("an offset that points back");
      putAt<std::uint32_t>(out_, at - 8, static_cast<std::uint32_t>(target - at));
    }
    return out_;
  }

 private:
  const Bytes& buf_;
  std::size_t shift_;
  Bytes out_;
  std::vector<std::pair<std::size_t, std::string>> later_;
  std::map<std::string, std::size_t> marks_;
};

// ---------------------------------------------------------------------------- limited time series
// The career data ends with the limited time series: a count, then one record each: stream id, sub
// type, start, end (u32 seconds), flag, value, 3 texts, value, 3 flags, 6 texts.
std::vector<SeriesDates> parseRecords(const Bytes& b, std::size_t at) {
  std::vector<SeriesDates> out;
  auto n = getAt<std::uint32_t>(b, at);
  std::size_t i = at + 4;
  auto u32 = [&b, &i] {
    auto v = getAt<std::uint32_t>(b, i);
    i += 4;
    return v;
  };
  auto text = [&b, &i, &u32] {
    auto size = u32();
    if (size > 4096) throw std::out_of_range("bad string");
    std::string v(b.begin() + static_cast<std::ptrdiff_t>(std::min(i, b.size())),
                  b.begin() + static_cast<std::ptrdiff_t>(std::min(i + size, b.size())));
    i += size;
    return v;
  };
  for (std::uint32_t k = 0; k < n; ++k) {
    SeriesDates s;
    s.at = i;
    s.stream = u32();
    s.kind = u32();
    s.start = u32();
    s.end = u32();
    i += 1;
    u32();
    s.folder = text();
    text();
    text();
    s.gateAt = i;
    s.gate = u32();
    i += 3;
    std::array<std::string, 6> rest;
    for (std::size_t t = 0; t < 6; ++t) {
      s.texts[t] = {i, getAt<std::uint32_t>(b, i)};
      rest[t] = text();
    }
    s.round = contains(rest[3], "_ROUND_") ? rest[3] : "";
    s.vp = startsWith(rest[0], "vp:") ? rest[0] : "";
    for (const auto& r : rest) {
      if (startsWith(r, "LTS_") || startsWith(r, "TTC_") || startsWith(r, "ES_") ||
          startsWith(r, "TD_")) {
        s.key = r;
        break;
      }
    }
    out.push_back(s);
  }
  return out;
}

// whether records start at `at`
bool parses(const Bytes& b, std::size_t at) {
  try {
    parseRecords(b, at);
    return true;
  } catch (const std::out_of_range&) {
    return false;  // not a record count here
  }
}

// where the count before the first record is (found from the first record's asset folder)
std::optional<std::size_t> recordsAt(const Bytes& b) {
  const std::string key = std::string("\x13\x00\x00\x00", 4) + "limited_time_series";
  auto it = std::search(b.begin(), b.end(), key.begin(), key.end());
  while (it != b.end()) {
    auto pos = static_cast<std::size_t>(it - b.begin());
    if (pos >= 25) {
      auto start = pos - 25;
      auto n = getAt<std::uint32_t>(b, start);
      if (n > 0 && n < 5000 && parses(b, start)) return start;
    }
    it = std::search(it + 1, b.end(), key.begin(), key.end());
  }
  return std::nullopt;
}

struct SeriesName {
  std::uint32_t id;
  std::string title;
  std::string about;
};

bool upperOrDigit(std::uint8_t c) {
  return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// the limited time series (type 7) of the series table at the start of the career data, in its
// order: id, title key, type, description key and more
std::vector<SeriesName> seriesNames(const Bytes& b, std::size_t end) {
  std::vector<SeriesName> out;
  const auto limit = std::min<std::size_t>({end, std::size_t{1} << 20, b.size()});
  std::size_t p = 0;
  while (p + 7 <= limit) {
    // a length byte, three zeros, a capital, then 2 to 89 capitals, digits or _
    if (!(b[p] >= 0x03 && b[p] <= 0x5a && b[p + 1] == 0 && b[p + 2] == 0 && b[p + 3] == 0 &&
          b[p + 4] >= 'A' && b[p + 4] <= 'Z')) {
      ++p;
      continue;
    }
    std::size_t q = p + 5;
    while (q < limit && q - (p + 5) < 89 && upperOrDigit(b[q])) ++q;
    if (q - (p + 5) < 2) {
      ++p;
      continue;
    }
    std::string text(b.begin() + static_cast<std::ptrdiff_t>(p + 4),
                     b.begin() + static_cast<std::ptrdiff_t>(q));
    const std::size_t j = p;
    p = q;
    try {
      if (j < 4 || getAt<std::uint32_t>(b, j) != text.size() ||
          !(contains(text, "TITLE") || contains(text, "NAME"))) {
        continue;
      }
      auto sid = getAt<std::uint32_t>(b, j - 4);
      auto kind = getAt<std::uint32_t>(b, j + 4 + text.size());
      if (sid >= 10000 || kind != 7) continue;
      auto k = j + 8 + text.size();
      auto n = getAt<std::uint32_t>(b, k);
      std::string about;
      if (n < 90 && n > 0 && k + 4 + n <= b.size()) {
        about.assign(b.begin() + static_cast<std::ptrdiff_t>(k + 4),
                     b.begin() + static_cast<std::ptrdiff_t>(k + 4 + n));
        if (!std::all_of(about.begin(), about.end(),
                         [](char c) { return upperOrDigit(static_cast<std::uint8_t>(c)); })) {
          about.clear();
        }
      }
      out.push_back({sid, text, about});
    } catch (const std::out_of_range&) {
      continue;  // past the end: not a series
    }
  }
  return out;
}

// "599GTO" -> "599Gto": each word's first letter capital, the others small
std::string titleCase(const std::string& text) {
  std::string out;
  bool afterLetter = false;
  for (char c : text) {
    bool letter = std::isalpha(static_cast<unsigned char>(c)) != 0;
    out += letter ? static_cast<char>(afterLetter ? std::tolower(static_cast<unsigned char>(c))
                                                  : std::toupper(static_cast<unsigned char>(c)))
                  : c;
    afterLetter = letter;
  }
  return out;
}

std::string seriesTitle(const SeriesDates& r, const std::string& key, const std::string& folder) {
  if (r.weekly) return "Weekly time trial";
  std::string name =
      !key.empty()
          ? key
          : folder.substr(folder.rfind('/') == std::string::npos ? 0 : folder.rfind('/') + 1);
  std::vector<std::string> parts;
  std::size_t from = 0;
  while (true) {
    auto at = name.find('_', from);
    parts.push_back(name.substr(from, at == std::string::npos ? std::string::npos : at - from));
    if (at == std::string::npos) break;
    from = at + 1;
  }
  static const std::set<std::string> kPrefixes = {"LTS", "TTC", "ES", "TD", "CLTS"};
  std::size_t first = 0;
  auto digits = [](const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
      return std::isdigit(static_cast<unsigned char>(c)) != 0;
    });
  };
  while (first < parts.size() && (kPrefixes.count(parts[first]) != 0 || digits(parts[first])))
    ++first;
  std::string words;
  for (std::size_t k = first; k < parts.size(); ++k) words += (k > first ? " " : "") + parts[k];
  for (const std::string junk :
       {" SERIES TITLE", " CONFIRMATION DIALOG", " SERIES DESC", " TIME TRIAL COMPETITION"}) {
    for (auto at = words.find(junk); at != std::string::npos; at = words.find(junk, at))
      words.erase(at, junk.size());
  }
  auto b = words.find_first_not_of(" \t\n\r");
  auto e = words.find_last_not_of(" \t\n\r");
  words = b == std::string::npos ? "" : words.substr(b, e - b + 1);
  return words.empty() ? "Series " + std::to_string(r.stream) : titleCase(words);
}

std::string replaceAll(std::string text, const std::string& what, const std::string& with) {
  for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
    text.replace(at, what.size(), with);
  }
  return text;
}

// the n-th record belongs to the n-th limited time series of the series table
void nameRecords(std::vector<SeriesDates>& records, const std::vector<SeriesName>& names) {
  const bool known = names.size() == records.size();
  for (std::size_t n = 0; n < records.size(); ++n) {
    auto& r = records[n];
    std::string name;
    if (known) {
      r.series = names[n].id;
      name = names[n].title;
      r.about = names[n].about;
    }
    // the weekly time trial has a card of its own on the time trial screen; every other series
    // (special events, time trial competitions) is a card in the hub of a championship round
    r.weekly = r.kind == 2 && (known ? name == "WTT_EVENT_NAME" : r.round.empty());
    std::string key = r.key;
    std::string folder = r.folder;
    if (!name.empty() && r.key.empty() &&
        (r.kind != 0 || r.folder.empty() || r.folder == "limited_time_series" ||
         !contains(r.folder, "season_"))) {
      key = replaceAll(replaceAll(name, "SERIES_TITLE_LTS_", ""), "SERIES_TITLE_", "");
      folder.clear();
    }
    r.title = seriesTitle(r, key, folder);
  }
}

}  // namespace

std::vector<RoundDates> championshipRounds(const Bytes& championships) {
  std::vector<RoundDates> out;
  for (const auto& r : rounds(championships)) out.push_back(r.dates);
  return out;
}

std::vector<std::string> moveRounds(Bytes& b, const std::map<std::string, Change>& changes,
                                    std::int64_t now) {
  std::vector<std::string> moved;
  const auto open = now + kKeepOpenDays * kDay;
  for (const auto& r : rounds(b)) {
    if (r.expiryAt && r.dates.expiry < now + kKeepOpenDays * kDay / 2) {
      putAt<std::uint32_t>(b, *r.expiryAt, static_cast<std::uint32_t>(open));
    }
    auto found = changes.find(r.dates.id);
    if (found == changes.end() || !r.startAt || !r.daysAt) continue;
    const auto& c = found->second;
    putAt<std::uint64_t>(b, *r.startAt, static_cast<std::uint64_t>(c.start));
    putAt<std::uint32_t>(b, *r.daysAt, static_cast<std::uint32_t>(c.days * kDay));
    if (r.expiryAt) {
      auto end =
          static_cast<double>(c.start) + c.days * kDay + static_cast<double>(kResultsDays * kDay);
      putAt<std::uint32_t>(b, *r.expiryAt,
                           static_cast<std::uint32_t>(std::max(end, static_cast<double>(open))));
    }
    moved.push_back(r.dates.id);
  }
  return moved;
}

Bytes withCards(const Bytes& buf, const std::map<std::string, std::vector<Card>>& cards) {
  const auto root = FlatTable::root(buf);
  const auto seasons = root.tables(0);
  // a card of the game to copy: series id, a list, seconds, three pictures, colour
  const std::vector<std::size_t> plain = {0, 4, 5, 6, 7, 8, 9};
  std::optional<FlatTable> model;
  for (const auto& s : seasons) {
    for (const auto& r : roundsOf(buf, s)) {
      for (const auto& c : r.tables(6)) {
        if (!model && c.stored() == plain) model = c;
      }
    }
  }
  struct Hit {
    std::size_t round;
    FlatTable table;
    const std::vector<Card>* cards;
  };
  std::vector<std::pair<std::size_t, std::vector<Hit>>> plan;
  for (std::size_t si = 0; si < seasons.size(); ++si) {
    std::vector<Hit> hit;
    auto list = roundsOf(buf, seasons[si]);
    for (std::size_t ri = 0; ri < list.size(); ++ri) {
      auto found = cards.find(list[ri].string(0));
      if (found != cards.end() && !found->second.empty())
        hit.push_back({ri, list[ri], &found->second});
    }
    if (!hit.empty()) plan.emplace_back(si, hit);
  }
  if (plan.empty() || !model) return buf;
  const auto fallback = root.table(1);  // the weekly time trial's pictures

  auto build = [&](std::size_t shift) {
    Front f(buf, shift);
    f.table(root, {0, 1, 2}, {{0, "seasons"}});
    f.mark("seasons");
    std::map<std::size_t, std::string> changed;
    for (const auto& [si, hit] : plan) changed[si] = "s" + std::to_string(si);
    f.align();
    f.word(static_cast<std::uint32_t>(seasons.size()));
    for (std::size_t si = 0; si < seasons.size(); ++si) {
      f.word(0);
      if (changed.count(si) != 0) {
        f.pointTo(f.here() - 4, changed[si]);
      } else {
        f.point(f.here() - 4, seasons[si].pos);
      }
    }
    for (const auto& [si, hit] : plan) {
      const auto& season = seasons[si];
      const auto tag = "s" + std::to_string(si);
      f.align(season.pos, 8);
      f.mark(tag);
      f.table(season, {0, 1, 2, 3, 4, 5, 6, 7, 8}, {{6, tag + "r"}});
      auto list = roundsOf(buf, season);
      std::map<std::size_t, std::string> fresh;
      for (const auto& h : hit) fresh[h.round] = tag + "r" + std::to_string(h.round);
      f.align();
      f.mark(tag + "r");
      f.word(static_cast<std::uint32_t>(list.size()));
      for (std::size_t ri = 0; ri < list.size(); ++ri) {
        f.word(0);
        if (fresh.count(ri) != 0) {
          f.pointTo(f.here() - 4, fresh[ri]);
        } else {
          f.point(f.here() - 4, list[ri].pos);
        }
      }
      for (const auto& h : hit) {
        const auto& more = *h.cards;
        const auto rtag = fresh[h.round];
        f.align(h.table.pos, 8);
        f.mark(rtag);
        f.table(h.table, {0, 1, 2, 3, 6, 7}, {{6, rtag + "c"}});
        f.align();
        f.mark(rtag + "c");
        std::vector<std::string> names;
        for (std::size_t k = 0; k < more.size(); ++k)
          names.push_back(rtag + "c" + std::to_string(k));
        std::vector<std::size_t> old;
        for (const auto& c : h.table.tables(6)) old.push_back(c.pos);
        f.vector(old, names);
        for (std::size_t k = 0; k < more.size(); ++k) {
          const auto& card = more[k];
          f.align(model->pos, 8);
          f.mark(names[k]);
          std::map<std::size_t, std::string> swap;
          if (card.pictures) {
            for (std::size_t n = 0; n < 3; ++n) swap[6 + n] = names[k] + "p" + std::to_string(n);
          }
          auto pos = f.table(*model, {4, 6, 7, 8, 9}, swap);
          f.putWord(pos + *model->offset(0) - model->pos, card.series);
          f.putWord(pos + *model->offset(5) - model->pos,
                    static_cast<std::uint32_t>(card.days * kDay));
          if (card.pictures) {
            for (std::size_t n = 0; n < 3; ++n) {
              f.align();
              f.mark(names[k] + "p" + std::to_string(n));
              f.string((*card.pictures)[n]);
            }
          } else {  // no pictures of its own: the time trial's
            for (auto [n, src] : {std::pair<std::size_t, std::size_t>{6, 0}, {7, 0}, {8, 1}}) {
              f.point(pos + *model->offset(n) - model->pos, *fallback.ref(src));
            }
          }
        }
      }
    }
    return f.done();
  };
  const auto size = build(std::size_t{1} << 24).size();  // the size does not depend on the shift
  const auto block = build(size);
  Bytes out(buf.begin(), buf.begin() + 8);
  out.insert(out.end(), block.begin(), block.end());
  out.insert(out.end(), buf.begin() + 8, buf.end());
  putAt<std::uint32_t>(out, 0,
                       static_cast<std::uint32_t>(8 + root.pos % 8));  // the copy of the root
  return out;
}

std::vector<SeriesDates> limitedSeries(const Bytes& b) {
  auto at = recordsAt(b);
  if (!at) return {};
  auto records = parseRecords(b, *at);
  nameRecords(records, seriesNames(b, *at));
  return records;
}

std::vector<std::uint32_t> moveSeries(Bytes& b, const std::map<std::uint32_t, Change>& changes) {
  std::vector<std::uint32_t> moved;
  std::vector<std::tuple<std::size_t, std::size_t, std::string>>
      texts;  // place, old size, new text
  for (const auto& r : limitedSeries(b)) {
    auto found = changes.find(r.stream);
    if (found == changes.end()) continue;
    const auto& c = found->second;
    putAt<std::uint32_t>(b, r.at + 8, static_cast<std::uint32_t>(c.start));
    putAt<std::uint32_t>(b, r.at + 12,
                         static_cast<std::uint32_t>(static_cast<double>(c.start) + c.days * kDay));
    moved.push_back(r.stream);
    // two time trial competitions showed only while EA's server said so: open
    if (r.kind == 2 && (r.gate == 1 || r.gate == 2)) putAt<std::uint32_t>(b, r.gateAt, 0xFFFFFFFFU);
    if (!c.round.empty() && r.weekly) {
      if (r.vp.empty()) {  // the points of a time trial go to a round
        texts.emplace_back(r.texts[0].first, r.texts[0].second, "vp:1000:" + c.round + ":regular");
      }
    } else if (!c.round.empty() && r.round.empty()) {
      // the game lists a special event only in the hub of the round its record names
      texts.emplace_back(r.texts[3].first, r.texts[3].second, c.round);
      if (!r.about.empty()) {  // its start dialog texts are no longer in the game: the description
        texts.emplace_back(r.texts[4].first, r.texts[4].second, r.about);
        texts.emplace_back(r.texts[5].first, r.texts[5].second, r.about);
      }
    }
  }
  std::sort(texts.rbegin(), texts.rend());  // from the end: earlier places stay where they are
  for (const auto& [pos, old, text] : texts) {
    Bytes fresh(4);
    putAt<std::uint32_t>(fresh, 0, static_cast<std::uint32_t>(text.size()));
    fresh.insert(fresh.end(), text.begin(), text.end());
    b.erase(b.begin() + static_cast<std::ptrdiff_t>(pos),
            b.begin() + static_cast<std::ptrdiff_t>(pos + 4 + old));
    b.insert(b.begin() + static_cast<std::ptrdiff_t>(pos), fresh.begin(), fresh.end());
  }
  return moved;
}

std::optional<std::pair<std::string, Change>> roundRotation(const std::vector<RoundDates>& rounds,
                                                            std::int64_t now) {
  std::vector<std::string> regular;  // the regular rounds: no rookie round, no season long one
  for (const auto& r : rounds) {
    if (!contains(r.id, "ROOKIE") && r.days < 100) regular.push_back(r.id);
  }
  if (regular.empty()) return std::nullopt;
  auto period = floorDiv(now - kMonday, kRoundDays * kDay);
  auto n = static_cast<std::int64_t>(regular.size());
  return std::pair{
      regular[static_cast<std::size_t>(((period % n) + n) % n)],
      Change{kMonday + period * kRoundDays * kDay, static_cast<double>(kRoundDays), {}}};
}

std::optional<std::pair<std::uint32_t, Change>> weeklyTimeTrial(
    const std::vector<std::uint32_t>& streams, std::int64_t now) {
  if (streams.empty()) return std::nullopt;
  auto week = floorDiv(now - kMonday, kWeek);
  auto n = static_cast<std::int64_t>(streams.size());
  return std::pair{streams[static_cast<std::size_t>(((week % n) + n) % n)],
                   Change{kMonday + week * kWeek, 7.0, {}}};
}

std::vector<std::uint32_t> seriesWithoutRound(const std::vector<SeriesDates>& series) {
  std::vector<std::uint32_t> out;
  for (const auto& r : series) {
    if (r.weekly ? r.vp.empty() : r.round.empty()) out.push_back(r.stream);
  }
  return out;
}

EventPlan planEvents(const std::vector<RoundDates>& allRounds,
                     const std::vector<SeriesDates>& series,
                     const std::map<std::string, Change>& scheduledRounds,
                     const std::map<std::uint32_t, Change>& scheduledSeries, std::int64_t now,
                     const Posters& posters) {
  EventPlan plan;
  plan.rounds = scheduledRounds;
  plan.series = scheduledSeries;
  std::vector<std::string> order;
  order.reserve(allRounds.size());
  for (const auto& r : allRounds) order.push_back(r.id);
  auto place = [&order](const std::string& id) {
    return static_cast<std::size_t>(std::find(order.begin(), order.end(), id) - order.begin());
  };
  // no round from the server: the round of the four weeks
  if (plan.rounds.empty()) {
    if (auto r = roundRotation(allRounds, now)) plan.rounds[r->first] = r->second;
  }
  // The rounds after the current one run with it: the game lends a special event's car only while
  // its round is live. The game takes the first live round in the data's order as the current one,
  // so the earlier rounds stay as they are. The later ones start before it and end an hour before
  // it.
  {
    std::size_t first = order.size();
    std::optional<std::int64_t> start;
    double end = 0;
    for (const auto& [id, c] : plan.rounds) {
      auto at = place(id);
      if (at == order.size()) continue;
      first = std::min(first, at);
      start = start ? std::min(*start, c.start) : c.start;
      end = std::max(end, static_cast<double>(c.start) + c.days * kDay);
    }
    if (start && end > static_cast<double>(now)) {
      auto begin = std::min(*start, now) - kHour;
      for (auto k = first + 1; k < order.size(); ++k) {
        plan.rounds.emplace(
            order[k],
            Change{begin, roundTo((end - kHour - static_cast<double>(begin)) / kDay, 4), {}});
      }
    }
  }
  // the weekly time trial of the week, unless the server runs one now
  std::vector<std::uint32_t> weekly;
  std::set<std::uint32_t> everyWeekly;
  for (const auto& r : series) {
    if (!r.weekly) continue;
    everyWeekly.insert(r.stream);
    if (!r.vp.empty()) weekly.push_back(r.stream);
  }
  bool own = std::any_of(plan.series.begin(), plan.series.end(), [&](const auto& item) {
    return everyWeekly.count(item.first) != 0 && live(item.second, now);
  });
  if (auto w = weeklyTimeTrial(weekly, now); w && !own && plan.series.count(w->first) == 0) {
    plan.series[w->first] = w->second;
  }
  // a series of earlier years runs in the round in progress: a card there, and its record names it
  auto without = seriesWithoutRound(series);
  std::set<std::uint32_t> homeless(without.begin(), without.end());
  if (std::none_of(plan.series.begin(), plan.series.end(),
                   [&](const auto& item) { return homeless.count(item.first) != 0; })) {
    return plan;
  }
  std::string home;
  for (const auto& [id, c] : plan.rounds) {
    if (place(id) < order.size() && live(c, now) && (home.empty() || place(id) < place(home)))
      home = id;
  }
  if (home.empty() && !order.empty()) home = order.back();
  if (home.empty()) return plan;
  std::map<std::uint32_t, const SeriesDates*> records;
  for (const auto& r : series) records[r.stream] = &r;
  for (auto& [stream, c] : plan.series) {
    auto found = records.find(stream);
    if (homeless.count(stream) == 0 || found == records.end() || found->second->series == 0)
      continue;
    const auto& r = *found->second;
    c.round = home;
    // no card for the community event: the hub cannot start one
    if (!r.weekly && r.kind != 1 && live(c, now)) {
      auto art = posters ? posters(r.series, r.title) : std::nullopt;
      if (art &&
          std::any_of(art->begin(), art->end(), [](const std::string& p) { return p.empty(); })) {
        art.reset();
      }
      plan.cards[home].push_back({r.series, r.kind != 2 ? c.days : 0.0, art});
    }
  }
  return plan;
}

}  // namespace rr3::gamefiles
