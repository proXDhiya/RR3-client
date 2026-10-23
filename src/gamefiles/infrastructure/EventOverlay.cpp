#include "gamefiles/infrastructure/EventOverlay.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>

#include "gamefiles/infrastructure/GameCipher.h"

namespace rr3::gamefiles {
namespace {

constexpr const char* kChampionships = "data/championships.bin.nct";
constexpr const char* kEvents = "data/events.dat.nct";
constexpr const char* kMarker = "data/.events-applied";
constexpr std::int64_t kHour = 3600;

Bytes readFile(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool writeFile(const std::filesystem::path& file, const Bytes& data) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  auto temporary = file;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!out) return false;
  }
  std::filesystem::rename(temporary, file, error);
  return !error;
}

// days since 1970-01-01 of a civil date (Howard Hinnant's algorithm)
std::int64_t daysFromCivil(std::int64_t y, unsigned m, unsigned d) {
  y -= m <= 2 ? 1 : 0;
  const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
  const auto yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

}  // namespace

std::optional<std::int64_t> isoSeconds(const std::string& text) {
  int y = 0;
  unsigned mo = 0;
  unsigned d = 0;
  unsigned h = 0;
  unsigned mi = 0;
  unsigned s = 0;
  if (std::sscanf(text.c_str(), "%d-%u-%uT%u:%u:%u", &y, &mo, &d, &h, &mi, &s) != 6) return std::nullopt;  // NOLINT
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60) return std::nullopt;
  if (text.back() != 'Z') return std::nullopt;  // UTC only, as the server writes its times
  return daysFromCivil(y, mo, d) * 86400 + static_cast<std::int64_t>(h) * kHour + mi * 60LL + s;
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

OverlayReport writeEventOverlay(const std::filesystem::path& depot, const std::filesystem::path& overlayDepot,
                                const std::vector<std::uint8_t>& library, const Schedule& schedule, std::int64_t now) {
  OverlayReport report;
  // the same schedule as last time, within the hour, with its copies there: nothing to write
  nlohmann::json key = {{"rounds", nlohmann::json::object()}, {"series", nlohmann::json::object()},
                        {"hour", now / kHour}, {"v", 1}};
  for (const auto& [id, w] : schedule.rounds) key["rounds"][id] = {w.start, w.end};
  for (const auto& [stream, w] : schedule.series) key["series"][std::to_string(stream)] = {w.start, w.end};
  auto marker = overlayDepot / kMarker;
  std::error_code error;
  if (std::ifstream in(marker); in) {
    std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (old == key.dump() && std::filesystem::exists(overlayDepot / kChampionships, error)) return report;
  }
  std::string why;
  auto cipher = GameCipher::fromLibrary(library, why);
  if (!cipher) {
    report.error = why;
    return report;
  }
  auto championships = cipher->apply(readFile(depot / kChampionships));
  if (championships.empty()) {
    report.error = "no championships in the game data";
    return report;
  }
  report.rounds = moveRounds(championships, schedule.rounds, now);
  bool ok = writeFile(overlayDepot / kChampionships, cipher->apply(championships));
  if (schedule.series.empty()) {
    std::filesystem::remove(overlayDepot / kEvents, error);
  } else {
    auto events = cipher->apply(readFile(depot / kEvents));
    report.series = moveSeries(events, schedule.series);
    ok = ok && writeFile(overlayDepot / kEvents, cipher->apply(events));
  }
  auto text = key.dump();
  ok = ok && writeFile(marker, Bytes(text.begin(), text.end()));
  report.written = ok;
  if (!ok) report.error = "the event copies could not be written";
  return report;
}

}  // namespace rr3::gamefiles
