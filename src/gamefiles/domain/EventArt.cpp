#include "gamefiles/domain/EventArt.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <regex>
#include <stdexcept>

namespace rr3::gamefiles {
namespace {

const std::set<std::string>& sponsors() {
  static const std::set<std::string> list = {"gameonix", "maplethorpe", "flags",    "flag",
                                             "mastare",  "quanticfire", "cabletop", "imsa",
                                             "pvp",      "r3spec",      "mpower",   "nismo"};
  return list;
}
// words that tell nothing about the car in a folder or picture name
const std::set<std::string>& noise() {
  static const std::set<std::string> list = [] {
    std::set<std::string> out = sponsors();
    for (const char* w :
         {"lts", "ttc",   "limited", "time",   "series", "tt",          "the", "of",
          "vs",  "v",     "versus",  "gt",     "car",    "sales",       "bg",  "logo",
          "ltd", "timed", "coupe",   "street", "title",  "championship"}) {
      out.insert(w);
    }
    return out;
  }();
  return list;
}
// words that do not name one car: makes, classes, trims. Two names are the same car when they share
// the words left over (chiron, evija, 962c, lc2).
const std::set<std::string>& generic() {
  static const std::set<std::string> list = {
      "acura",       "alfa",        "romeo",     "aston",      "martin",     "audi",
      "bentley",     "bmw",         "brabham",   "bugatti",    "cadillac",   "caterham",
      "chevrolet",   "chevy",       "dodge",     "ferrari",    "ford",       "hennessey",
      "honda",       "hyundai",     "jaguar",    "koenigsegg", "ktm",        "lamborghini",
      "lancia",      "lexus",       "lotus",     "mazda",      "mclaren",    "mercedes",
      "amg",         "mitsubishi",  "morgan",    "nissan",     "nismo",      "oreca",
      "pagani",      "pininfarina", "porsche",   "radical",    "renault",    "rimac",
      "shelby",      "spada",       "subaru",    "toyota",     "volkswagen", "vw",
      "formula",     "f1",          "e",         "nascar",     "imsa",       "wrc",
      "lego",        "rr3",         "esport",    "esports",    "gt1",        "gt2",
      "gt3",         "gt4",         "gte",       "gtr",        "gts",        "gtb",
      "gto",         "evo",         "rs",        "r",          "s",          "x",
      "rsr",         "sv",          "ss",        "lm",         "le",         "mans",
      "hybrid",      "concept",     "turbo",     "super",      "sport",      "clubsport",
      "spec",        "r3",          "rerun",     "season",     "reward",     "birthday",
      "bday",        "celebration", "challenge", "showdown",   "duo",        "endurance",
      "edition",     "cup",         "racing",    "race",       "touring",    "road",
      "rally",       "rally1",      "dpi",       "lmp1",       "lmp2",       "lmdh",
      "spyder",      "speed",       "911",       "new",        "mini",       "practice",
      "astonmartin", "amr",         "pro",       "monza",      "redbull",    "ring",
      "camaro"};
  return list;
}
// the plain background of the time trials (another car's would mislead)
constexpr const char* kPlain = "ltd_timed_series/weekly_time_trial/lts_bg.png";
// kinds of racing the game has newer art for: an old series of the kind takes it
const std::vector<std::pair<std::regex, std::string>>& families() {
  static const std::vector<std::pair<std::regex, std::string>> list = {
      {std::regex(R"(formula[ _]?(1|one)|\bf1\b|_f1_|^f1)"), "f1_2024_ttc"},
      {std::regex(R"(formula[ _]?e|formulae|\bfe\b)"), "formula_e_2021"},
      {std::regex(R"(nascar|daytona)"), "nascar_daytona_2021_ttc"},
      {std::regex(R"(\bwrc\b|rally)"), "wrc_2024_ttc"}};
  return list;
}
constexpr std::array<const char*, 4> kPictureKeys = {"background_image", "car_image",
                                                     "sponsor_image", "ttc_race_now_image"};

std::string lower(std::string text) {
  for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}
std::string lastPart(const std::string& path) {
  auto at = path.rfind('/');
  return at == std::string::npos ? path : path.substr(at + 1);
}
bool startsWith(const std::string& text, const std::string& part) { return text.starts_with(part); }
bool endsWith(const std::string& text, const std::string& part) {
  return text.size() >= part.size() &&
         text.compare(text.size() - part.size(), part.size(), part) == 0;
}
bool alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

// the lower case runs of letters and digits ("" first when the text starts with another sign)
std::vector<std::string> tokens(const std::string& text) {
  std::vector<std::string> out;
  std::string word;
  bool any = false;
  for (char c : lower(text)) {
    if (alnum(c)) {
      word += c;
      any = true;
    } else if (any || out.empty()) {
      out.push_back(word);
      word.clear();
      any = false;
    }
  }
  out.push_back(word);
  return out;
}

bool isYear(const std::string& w) {
  return w.size() == 4 && (startsWith(w, "19") || startsWith(w, "20")) &&
         std::isdigit(static_cast<unsigned char>(w[2])) &&
         std::isdigit(static_cast<unsigned char>(w[3]));
}

std::set<std::string> words(const std::string& text) {
  std::set<std::string> out;
  for (const auto& w : tokens(text)) {
    if (!w.empty() && noise().count(w) == 0 && !isYear(w)) out.insert(w);
  }
  return out;
}

std::set<std::string> model(const std::string& text) {
  std::set<std::string> out;
  for (const auto& w : words(lastPart(text))) {
    if (generic().count(w) == 0 && w.size() > 1) out.insert(w);
  }
  return out;
}

std::vector<int> years(const std::string& text) {
  std::vector<int> out;
  const auto t = lastPart(text);
  for (std::size_t i = 0; i + 4 <= t.size(); ++i) {
    auto digit = [&t](std::size_t k) {
      return k < t.size() && std::isdigit(static_cast<unsigned char>(t[k])) != 0;
    };
    if ((i > 0 && digit(i - 1)) || digit(i + 4)) continue;
    auto w = t.substr(i, 4);
    if (isYear(w)) out.push_back(std::stoi(w));
  }
  return out;
}

std::string sponsor(const std::string& text) {
  auto first = tokens(lastPart(text)).front();
  if (sponsors().count(first) == 0) return "";
  return first == "flags" ? "flag" : first;
}

std::size_t common(const std::set<std::string>& a, const std::set<std::string>& b) {
  return static_cast<std::size_t>(
      std::count_if(a.begin(), a.end(), [&b](const auto& w) { return b.count(w) != 0; }));
}

// how alike two names are, 0 unless they name the same car: at least half of their model words
// shared
double alike(const std::string& want, const std::string& have) {
  auto a = model(want);
  auto b = model(have);
  auto both = common(a, b);
  auto either = a.size() + b.size() - both;
  if (a.empty() || b.empty() || both * 2 < either) return 0.0;
  auto ya = years(want);
  auto yb = years(have);
  if (!ya.empty() && !yb.empty() && std::abs(ya[0] - yb[0]) > 5) return 0.0;  // another generation
  auto every = common(words(lastPart(want)), words(lastPart(have)));
  auto s = sponsor(want);
  return static_cast<double>(both) / static_cast<double>(either) +
         0.1 * static_cast<double>(every) + (!s.empty() && s == sponsor(have) ? 0.05 : 0);
}

std::string text(const Bytes& b, std::size_t& i) {
  auto n = getAt<std::uint32_t>(b, i);
  if (i + 4 + n > b.size()) throw std::out_of_range("past the end");
  std::string v(b.begin() + static_cast<std::ptrdiff_t>(i + 4),
                b.begin() + static_cast<std::ptrdiff_t>(i + 4 + n));
  i += 4 + n;
  return v;
}

void putText(Bytes& out, const std::string& v) {
  auto at = out.size();
  out.resize(at + 4);
  putAt<std::uint32_t>(out, at, static_cast<std::uint32_t>(v.size()));
  out.insert(out.end(), v.begin(), v.end());
}

std::string slashes(std::string v) {
  std::replace(v.begin(), v.end(), '\\', '/');
  return v;
}

}  // namespace

std::optional<SeriesLayouts> readSeriesLayouts(const Bytes& b) {
  try {
    SeriesLayouts out;
    out.version = getAt<std::uint32_t>(b, 0);
    auto count = getAt<std::uint32_t>(b, 4);
    std::size_t i = 8;
    for (std::uint32_t k = 0; k < count; ++k) {
      SeriesLayout e;
      e.series = getAt<std::uint32_t>(b, i);
      i += 4;
      e.folder = text(b, i);
      auto n = getAt<std::uint32_t>(b, i);
      i += 4;
      for (std::uint32_t v = 0; v < n; ++v) {
        auto name = text(b, i);
        e.values.emplace_back(name, text(b, i));
      }
      out.entries.push_back(std::move(e));
    }
    if (i != b.size()) return std::nullopt;  // another format
    return out;
  } catch (const std::out_of_range&) {
    return std::nullopt;
  }
}

Bytes writeSeriesLayouts(const SeriesLayouts& table) {
  Bytes out(8);
  putAt<std::uint32_t>(out, 0, table.version);
  putAt<std::uint32_t>(out, 4, static_cast<std::uint32_t>(table.entries.size()));
  for (const auto& e : table.entries) {
    auto at = out.size();
    out.resize(at + 4);
    putAt<std::uint32_t>(out, at, e.series);
    putText(out, e.folder);
    at = out.size();
    out.resize(at + 4);
    putAt<std::uint32_t>(out, at, static_cast<std::uint32_t>(e.values.size()));
    for (const auto& [k, v] : e.values) {
      putText(out, k);
      putText(out, v);
    }
  }
  return out;
}

Pictures::Pictures(std::set<std::string> all) : all_(std::move(all)) {
  const std::string prefix = "ltd_timed_series/";
  for (const auto& path : all_) {
    if (!startsWith(path, prefix)) continue;
    auto rest = path.substr(prefix.size());
    auto slash = rest.find('/');
    if (slash == std::string::npos) continue;
    folders_[rest.substr(0, slash)].insert(rest.substr(slash + 1));
  }
}

template <typename Need>
std::optional<std::pair<std::string, std::string>> Pictures::best(const std::string& folder,
                                                                  Need need) const {
  double top = 0.0;
  std::optional<std::pair<std::string, std::string>> found;
  for (const auto& [other, names] : folders_) {
    auto name = std::find_if(names.begin(), names.end(), need);
    double score = name != names.end() ? alike(folder, other) : 0.0;
    if (score > top) {
      top = score;
      found = std::pair{other, *name};
    }
  }
  return found;
}

template <typename Need>
std::optional<std::pair<std::string, std::string>> Pictures::family(const std::string& name,
                                                                    Need need) const {
  auto low = lastPart(lower(name));
  std::replace(low.begin(), low.end(), '_', ' ');
  for (const auto& [pattern, folder] : families()) {
    auto names = folders_.find(folder);
    if (names == folders_.end()) continue;
    auto pick = std::find_if(names->second.begin(), names->second.end(), need);
    if (pick != names->second.end() && std::regex_search(low, pattern))
      return std::pair{folder, *pick};
  }
  return std::nullopt;
}

std::string Pictures::standIn(const std::string& kind, const std::string& original) const {
  auto value = slashes(original);
  if (has(value)) return value;
  auto slash = value.rfind('/');
  if (slash == std::string::npos) return "";
  auto folder = value.substr(0, slash);
  auto name = value.substr(slash + 1);
  auto path = [](const std::pair<std::string, std::string>& hit) {
    return "ltd_timed_series/" + hit.first + "/" + hit.second;
  };
  if (kind == "car_image") {
    static const std::regex sales(R"(car_sales_car_(\d+)\.png)");
    if (std::regex_match(name, sales)) {  // the car's sales picture
      for (const auto& p : all_) {
        if (startsWith(p, "car_sales/") && endsWith(p, "/" + name)) return p;
      }
    }
    auto hit = best(folder, [](const std::string& n) {
      return n.find('/') == std::string::npos && n.find("car") != std::string::npos &&
             n.find("logo") == std::string::npos;
    });
    return hit ? path(*hit) : "";
  }
  if (kind == "sponsor_image") {  // the same logo in a newer series' folder
    for (const auto& p : all_) {
      if (startsWith(p, "ltd_timed_series/") && endsWith(p, "/" + name) &&
          std::count(p.begin(), p.end(), '/') == 2) {
        return p;
      }
    }
    return "";
  }
  // backgrounds: the same car's, else the kind of racing's, else the plain one of the time trials
  auto wide = [](const std::string& n) {
    return n.find('/') == std::string::npos && endsWith(n, "bg.png") &&
           n.find("card") == std::string::npos;
  };
  auto hit = best(folder, wide);
  if (!hit) hit = family(folder, wide);
  if (hit) return path(*hit);
  return has(kPlain) ? kPlain : "";
}

std::optional<std::array<std::string, 3>> Pictures::posters(const std::string& name) const {
  auto full = [](const std::string& n) { return startsWith(n, "large/"); };
  std::optional<std::pair<std::string, std::string>> hit;
  if (!name.empty()) hit = best(name, full);
  if (!hit) hit = family(name, full);
  if (!hit) return std::nullopt;
  const auto& names = folders_.at(hit->first);
  auto pick = [&](const std::string& part, const std::string& fallback) {
    for (const auto& n : names) {
      if (startsWith(n, part + "/")) return "ltd_timed_series/" + hit->first + "/" + n;
    }
    return fallback;
  };
  auto large = pick("large", "");
  return std::array<std::string, 3>{large, pick("splash", large), pick("card", "")};
}

std::vector<std::string> atlasImages(const std::string& atlas) {
  std::vector<std::string> out;
  const std::string open = "<image name=\"";
  for (auto at = atlas.find(open); at != std::string::npos; at = atlas.find(open, at + 1)) {
    auto from = at + open.size();
    auto close = atlas.find('"', from);
    if (close == std::string::npos || close == from) continue;
    auto end = atlas.find('>', close);
    auto tag =
        atlas.substr(close + 1, end == std::string::npos ? std::string::npos : end - close - 1);
    static const std::regex size(R"( width="\d+" height="\d+")");
    if (std::regex_search(tag, size)) out.push_back(atlas.substr(from, close - from));
  }
  return out;
}

int repairPictures(SeriesLayouts& table, const Pictures& pictures) {
  int changed = 0;
  for (auto& e : table.entries) {
    for (auto& [k, v] : e.values) {
      if (std::find(kPictureKeys.begin(), kPictureKeys.end(), k) == kPictureKeys.end()) continue;
      if (!endsWith(lower(v), ".png") || pictures.has(slashes(v))) continue;
      auto other = pictures.standIn(k == "ttc_race_now_image" ? "background_image" : k, v);
      if (!other.empty()) {
        v = other;
        ++changed;
      }
    }
  }
  return changed;
}

std::optional<std::size_t> retirementAt(const Bytes& desc) {
  // the run is: u32 flag, i64 release time, u32, a text, i64 retired, i64 warning, three u32 prices
  auto aTime = [](std::int64_t v) { return v == 0 || (v > 1200000000 && v < 2300000000); };
  for (std::size_t p = 0; p + 60 < desc.size(); ++p) {
    if (getAt<std::uint32_t>(desc, p) > 1) continue;
    auto release = getAt<std::int64_t>(desc, p + 4);
    auto n = getAt<std::uint32_t>(desc, p + 16);
    auto at = p + 20 + n;
    if (n > 80 || !aTime(release) || at + 28 > desc.size()) continue;
    if (!std::all_of(desc.begin() + static_cast<std::ptrdiff_t>(p + 20),
                     desc.begin() + static_cast<std::ptrdiff_t>(at),
                     [](std::uint8_t c) { return c >= 0x20 && c <= 0x7e; })) {
      continue;
    }
    auto retired = getAt<std::int64_t>(desc, at);
    auto warning = getAt<std::int64_t>(desc, at + 8);
    auto top = std::max({getAt<std::uint32_t>(desc, at + 16), getAt<std::uint32_t>(desc, at + 20),
                         getAt<std::uint32_t>(desc, at + 24)});
    if (retired > 1200000000 && retired < 2300000000 && aTime(warning) && top < 100000000)
      return at;
  }
  return std::nullopt;
}

std::vector<std::string> carFiles(const Bytes& list) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i + 4 <= list.size()) {
    auto n = getAt<std::uint32_t>(list, i);
    auto end = std::min(list.size(), i + 4 + n);
    out.emplace_back(list.begin() + static_cast<std::ptrdiff_t>(i + 4),
                     list.begin() + static_cast<std::ptrdiff_t>(end));
    i += 4 + n;
  }
  return out;
}

std::set<std::string> screenParts(const std::string& screen) {
  std::set<std::string> out;
  const std::string key = "id_string=\"";
  for (auto at = screen.find(key); at != std::string::npos; at = screen.find(key, at + 1)) {
    auto from = at + key.size();
    auto close = screen.find('"', from);
    if (close != std::string::npos && close > from) out.insert(screen.substr(from, close - from));
  }
  return out;
}

bool lacksCardStack(const std::set<std::string>& current, const std::set<std::string>& own) {
  return std::any_of(current.begin(), current.end(), [&own](const std::string& part) {
    return part.find("CARD_STACK") != std::string::npos && own.count(part) == 0;
  });
}

}  // namespace rr3::gamefiles
