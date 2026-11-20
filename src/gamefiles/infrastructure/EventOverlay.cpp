#include "gamefiles/infrastructure/EventOverlay.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>

#include "gamefiles/domain/EventArt.h"
#include "gamefiles/infrastructure/GameCipher.h"

namespace rr3::gamefiles {
namespace {

namespace fs = std::filesystem;

fs::path championshipsFile() { return fs::path("data") / "championships.bin.nct"; }
fs::path eventsFile() { return fs::path("data") / "events.dat.nct"; }
fs::path layoutsFile() { return fs::path("data") / "lud.dat.nct"; }
fs::path markerFile() { return fs::path("data") / ".events-applied"; }
fs::path carsFolder() { return fs::path("vehicles") / "data"; }
fs::path screensFolder() { return fs::path("gui") / "processed" / "limited_time_series"; }
fs::path sheetsFolder() { return fs::path("gui_assets") / "960x640"; }
constexpr int kVersion = 2;  // of what the marker holds

Bytes readFile(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool writeFile(const fs::path& file, const Bytes& data) {
  std::error_code error;
  fs::create_directories(file.parent_path(), error);
  auto temporary = file;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()),
              static_cast<std::streamsize>(data.size()));
    if (!out) return false;
  }
  fs::rename(temporary, file, error);
  return !error;
}

std::string asText(const Bytes& b) { return {b.begin(), b.end()}; }

// days since 1970-01-01 of a civil date (Howard Hinnant's algorithm)
std::int64_t daysFromCivil(std::int64_t y, unsigned m, unsigned d) {
  y -= m <= 2 ? 1 : 0;
  const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
  const auto yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

Change change(const Window& w) {
  return {w.start, static_cast<double>(w.end - w.start) / kDay, {}};
}

// every picture of the game's menu picture sheets
Pictures loadPictures(const fs::path& depot) {
  std::set<std::string> all;
  const auto root = depot / sheetsFolder();
  std::error_code error;
  for (fs::recursive_directory_iterator it(root, error), end; !error && it != end;
       it.increment(error)) {
    if (it->path().filename().string().starts_with('.')) {  // hidden folders are not the game's
      if (it->is_directory()) it.disable_recursion_pending();
      continue;
    }
    if (it->path().filename() != "sprites.android.atlas") continue;
    auto folder = it->path().parent_path().lexically_relative(root).generic_string();
    for (const auto& name : atlasImages(asText(readFile(it->path())))) {
      std::string path = folder;
      path += '/';
      path += name;
      all.insert(std::move(path));
    }
  }
  return Pictures(std::move(all));
}

struct Art {
  int pictures = 0;
  int cars = 0;
  int screens = 0;
};

// the pictures, cars and screens the series of earlier years need; oldScreens: when one runs
Art writeArt(const fs::path& depot, const fs::path& overlayDepot, const GameCipher& cipher,
             const Pictures& pictures, const std::optional<SeriesLayouts>& layouts,
             const std::vector<SeriesDates>& series, bool oldScreens) {
  Art art;
  if (layouts) {
    auto table = *layouts;
    art.pictures = repairPictures(table, pictures);
    if (art.pictures > 0)
      writeFile(overlayDepot / layoutsFile(), cipher.apply(writeSeriesLayouts(table)));
  }
  for (const auto& name :
       carFiles(cipher.apply(readFile(depot / carsFolder() / "cardesc.list.nct")))) {
    auto file = carsFolder() / (name + ".nct");
    auto desc = cipher.apply(readFile(depot / file));
    auto at = retirementAt(desc);
    if (!at) continue;
    putAt<std::int64_t>(desc, *at, 0);
    putAt<std::int64_t>(desc, *at + 8, 0);
    if (writeFile(overlayDepot / file, cipher.apply(desc))) ++art.cars;
  }
  // the screens of 2016 to 2018 the game now crashes on: the current screen of the same name
  std::map<fs::path, fs::path> fixes;
  if (oldScreens) {
    std::map<std::string, std::map<std::string, std::set<std::string>>> current;
    for (const std::string base : {"common", "common_competition"}) {
      std::error_code error;
      for (const auto& f : fs::directory_iterator(depot / screensFolder() / base, error)) {
        auto name = f.path().filename().string();
        if (name != "LocalStyles.gui")
          current[base][name] = screenParts(asText(cipher.apply(readFile(f.path()))));
      }
    }
    std::set<std::pair<std::string, bool>> folders;
    for (const auto& r : series) {
      if (!r.weekly && r.round.empty()) {
        auto folder = r.folder;
        std::replace(folder.begin(), folder.end(), '\\', '/');
        folders.emplace(folder, r.kind == 2);
      }
    }
    for (const auto& [folder, competition] : folders) {
      auto name = folder.substr(folder.rfind('/') == std::string::npos ? 0 : folder.rfind('/') + 1);
      if (!folder.starts_with("limited_time_series/") || name.starts_with("common")) continue;
      const auto& base = current[competition ? "common_competition" : "common"];
      std::error_code error;
      for (const auto& f : fs::directory_iterator(depot / screensFolder() / name, error)) {
        auto file = f.path().filename().string();
        auto found = base.find(file);
        if (found == base.end()) continue;
        if (lacksCardStack(found->second, screenParts(asText(cipher.apply(readFile(f.path())))))) {
          fixes[screensFolder() / name / file] =
              screensFolder() / (competition ? "common_competition" : "common") / file;
        }
      }
    }
  }
  std::error_code error;
  std::vector<fs::path> stale;  // copies of an earlier choice
  for (fs::recursive_directory_iterator it(overlayDepot / screensFolder(), error), end;
       !error && it != end; it.increment(error)) {
    if (it->is_regular_file() && fixes.count(it->path().lexically_relative(overlayDepot)) == 0) {
      stale.push_back(it->path());
    }
  }
  for (const auto& p : stale) fs::remove(p, error);
  for (const auto& [target, source] : fixes) {
    if (writeFile(overlayDepot / target, readFile(depot / source))) ++art.screens;
  }
  return art;
}

}  // namespace

std::optional<std::int64_t> isoSeconds(const std::string& text) {
  int y = 0;
  unsigned mo = 0;
  unsigned d = 0;
  unsigned h = 0;
  unsigned mi = 0;
  unsigned s = 0;
  // NOLINTNEXTLINE
  if (std::sscanf(text.c_str(), "%d-%u-%uT%u:%u:%u", &y, &mo, &d, &h, &mi, &s) != 6)
    return std::nullopt;
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60) return std::nullopt;
  if (text.back() != 'Z') return std::nullopt;  // UTC only, as the server writes its times
  return daysFromCivil(y, mo, d) * kDay + static_cast<std::int64_t>(h) * 3600 + mi * 60LL + s;
}

std::optional<Schedule> parseSchedule(const std::string& json) {
  auto data = nlohmann::json::parse(json, nullptr, false);
  if (!data.is_object()) return std::nullopt;
  Schedule out;
  auto window = [](const nlohmann::json& item) -> std::optional<Window> {
    if (!item.contains("start") || !item.contains("end")) return std::nullopt;
    auto start = isoSeconds(item["start"].get<std::string>());
    auto end = isoSeconds(item["end"].get<std::string>());
    if (!start || !end || *end <= *start) return std::nullopt;
    return Window{*start, *end};
  };
  for (const auto& r : data.value("rounds", nlohmann::json::array())) {
    auto w = window(r);
    if (w && r.contains("roundId")) out.rounds[r["roundId"].get<std::string>()] = *w;
  }
  for (const auto& s : data.value("series", nlohmann::json::array())) {
    auto w = window(s);
    if (w && s.contains("stream")) out.series[s["stream"].get<std::uint32_t>()] = *w;
  }
  return out;
}

OverlayReport writeEventOverlay(const fs::path& depot, const fs::path& overlayDepot,
                                const std::vector<std::uint8_t>& library, const Schedule& schedule,
                                std::int64_t now) {
  OverlayReport report;
  std::string why;
  auto cipher = GameCipher::fromLibrary(library, why);
  if (!cipher) {
    report.error = why;
    return report;
  }
  auto championships = cipher->apply(readFile(depot / championshipsFile()));
  auto events = cipher->apply(readFile(depot / eventsFile()));
  if (championships.empty() || events.empty()) {
    report.error = "no event data in the game data";
    return report;
  }
  const auto rounds = championshipRounds(championships);
  const auto series = limitedSeries(events);
  const auto layouts = readSeriesLayouts(cipher->apply(readFile(depot / layoutsFile())));
  std::optional<Pictures> pictures;  // read when a card or the overlay needs them
  auto loaded = [&]() -> const Pictures& {
    if (!pictures) pictures = loadPictures(depot);
    return *pictures;
  };
  std::map<std::uint32_t, std::string> folders;  // series id: its layout folder
  if (layouts) {
    for (const auto& e : layouts->entries) {
      auto folder = e.folder;
      std::replace(folder.begin(), folder.end(), '\\', '/');
      folders.emplace(e.series, folder);
    }
  }
  auto posters = [&](std::uint32_t id, const std::string& title) {
    auto found = folders.find(id);
    auto name = found != folders.end() && !found->second.empty() ? found->second : title;
    return loaded().posters(name);
  };
  std::map<std::string, Change> scheduledRounds;
  std::map<std::uint32_t, Change> scheduledSeries;
  for (const auto& [id, w] : schedule.rounds) scheduledRounds[id] = change(w);
  for (const auto& [stream, w] : schedule.series) scheduledSeries[stream] = change(w);
  auto plan = planEvents(rounds, series, scheduledRounds, scheduledSeries, now, posters);

  // the same plan as last time, with its copies there: nothing to write
  nlohmann::json key = {{"rounds", nlohmann::json::object()},
                        {"series", nlohmann::json::object()},
                        {"cards", nlohmann::json::object()},
                        {"v", kVersion}};
  for (const auto& [id, c] : plan.rounds) key["rounds"][id] = {c.start, c.days};
  for (const auto& [stream, c] : plan.series)
    key["series"][std::to_string(stream)] = {c.start, c.days, c.round};
  for (const auto& [home, cards] : plan.cards) {
    for (const auto& c : cards) {
      key["cards"][home].push_back(
          {c.series, c.days, c.pictures ? nlohmann::json(*c.pictures) : nlohmann::json()});
    }
  }
  auto marker = overlayDepot / markerFile();
  std::error_code error;
  if (std::ifstream in(marker); in) {
    std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (old == key.dump() && fs::exists(overlayDepot / championshipsFile(), error) &&
        (plan.series.empty() || fs::exists(overlayDepot / eventsFile(), error))) {
      return report;
    }
  }
  bool oldScreens = false;
  for (const auto& r : series) {
    if (!r.weekly && r.round.empty() && plan.series.count(r.stream) != 0) oldScreens = true;
  }
  try {
    auto art = writeArt(depot, overlayDepot, *cipher, loaded(), layouts, series, oldScreens);
    report.pictures = art.pictures;
    report.cars = art.cars;
    report.screens = art.screens;
  } catch (const std::exception& e) {
    std::cerr << "events: the series pictures stay as they are (" << e.what() << ")\n";
  }
  auto withMore = withCards(championships, plan.cards);
  report.rounds = moveRounds(withMore, plan.rounds, now);
  bool ok = writeFile(overlayDepot / championshipsFile(), cipher->apply(withMore));
  if (plan.series.empty()) {
    fs::remove(overlayDepot / eventsFile(), error);
  } else {
    report.series = moveSeries(events, plan.series);
    ok = ok && writeFile(overlayDepot / eventsFile(), cipher->apply(events));
  }
  auto text = key.dump();
  ok = ok && writeFile(marker, Bytes(text.begin(), text.end()));
  report.written = ok;
  if (!ok) report.error = "the event copies could not be written";
  return report;
}

}  // namespace rr3::gamefiles
