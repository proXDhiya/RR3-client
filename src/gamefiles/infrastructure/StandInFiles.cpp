#include "gamefiles/infrastructure/StandInFiles.h"

#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <system_error>

#include "gamefiles/domain/StandIns.h"
#include "gamefiles/infrastructure/AssetCache.h"

namespace rr3::gamefiles {

StandInReport writeStandIns(const std::filesystem::path& depot, const std::filesystem::path& overlayDepot) {
  namespace fs = std::filesystem;
  StandInReport report;
  auto list = depot / kAssetCache;
  std::error_code error;
  auto time = fs::last_write_time(list, error);
  if (error) return report;  // no asset list: nothing to stand in for
  auto stamp = static_cast<std::int64_t>(time.time_since_epoch().count());
  auto planFile = overlayDepot / kStandInPlan;
  if (std::ifstream in(planFile); in) {
    auto old = nlohmann::json::parse(in, nullptr, false);
    if (!old.is_discarded() && old.value("stamp", std::int64_t{-1}) == stamp && old.contains("plan")) {
      bool all = true;
      for (const auto& [p, from] : old["plan"].items()) all = all && fs::is_regular_file(overlayDepot / p, error);
      if (all) {
        report.planned = old["plan"].size();
        return report;
      }
    }
  }
  std::map<std::string, std::string> listed;
  std::ifstream in(list);
  for (std::string line; std::getline(in, line);) {
    auto tab = line.find('\t');
    if (tab == std::string::npos || line.empty() || line[0] != '/') continue;
    auto end = line.find('\t', tab + 1);
    listed[line.substr(1, tab - 1)] = line.substr(tab + 1, end == std::string::npos ? std::string::npos : end - tab - 1);
  }
  auto plan = planStandIns(listed, [&depot](const std::string& p) {
    std::error_code e;
    return fs::is_regular_file(depot / p, e);
  });
  nlohmann::json kept = {{"stamp", stamp}, {"plan", nlohmann::json::object()}};
  for (const auto& [p, from] : plan) {
    auto target = overlayDepot / p;
    fs::create_directories(target.parent_path(), error);
    if (!fs::is_regular_file(target, error) || fs::file_size(target, error) != fs::file_size(depot / from, error)) {
      fs::copy_file(depot / from, target, fs::copy_options::overwrite_existing, error);
      if (error) {
        report.error = p + ": " + error.message();
        continue;
      }
      ++report.written;
    }
    kept["plan"][p] = from;
  }
  report.planned = plan.size();
  fs::create_directories(overlayDepot, error);
  auto temporary = planFile;
  temporary += ".tmp";
  {
    std::ofstream out(temporary);
    out << kept.dump(1);
  }
  fs::rename(temporary, planFile, error);
  if (error) report.error = std::string(kStandInPlan) + ": " + error.message();
  return report;
}

}  // namespace rr3::gamefiles
