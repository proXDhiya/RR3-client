#include "gamefiles/infrastructure/AssetCache.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

#include "gamefiles/infrastructure/Md5.h"

namespace rr3::gamefiles {
namespace {

constexpr std::size_t kMd5Length = 32;

std::string readAll(const std::filesystem::path& file, bool& ok) {
  std::ifstream in(file, std::ios::binary);
  ok = static_cast<bool>(in);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> split(const std::string& text, char by) {
  std::vector<std::string> out;
  std::string piece;
  std::istringstream in(text);
  while (std::getline(in, piece, by)) out.push_back(piece);
  return out;
}

// {path: md5} of the updates list whose file is on disk with exactly that MD5
std::map<std::string, std::string> wanted(const std::filesystem::path& depot) {
  std::map<std::string, std::string> out;
  bool ok = false;
  auto text = readAll(depot / kAssetUpdates, ok);
  for (const auto& line : split(text, '\n')) {
    auto fields = split(line, '\t');
    if (fields.size() < 2 || fields[0].empty() || fields[0][0] != '/' ||
        fields[1].size() != kMd5Length)
      continue;
    auto file = depot / std::filesystem::path(fields[0]).relative_path();
    if (md5File(file) == fields[1]) out[fields[0]] = fields[1];
  }
  return out;
}

}  // namespace

AssetCacheReport repairAssetCache(const std::filesystem::path& depot,
                                  const std::filesystem::path& overlayDepot) {
  AssetCacheReport report;
  auto want = wanted(depot);
  if (want.empty()) return report;
  auto overlay = overlayDepot / kAssetCache;
  bool ok = false;
  auto data = readAll(std::filesystem::exists(overlay) ? overlay : depot / kAssetCache, ok);
  if (!ok || data.find('\n') == std::string::npos) return report;
  bool all = std::all_of(want.begin(), want.end(), [&data](const auto& entry) {
    return data.find("\n" + entry.first + "\t" + entry.second + "\n") != std::string::npos;
  });
  if (all) return report;
  auto head = data.substr(0, data.find('\n') + 1);
  std::vector<std::string> body;
  for (auto& line : split(data.substr(head.size()), '\n')) {
    if (!line.empty()) body.push_back(line);
  }
  auto keyOf = [](const std::string& line) { return line.substr(0, line.find('\t')); };
  for (const auto& [name, md5] : want) {
    std::string line = name;
    line.append("\t").append(md5);
    auto found = std::find_if(body.begin(), body.end(),
                              [&](const std::string& l) { return keyOf(l) == name; });
    if (found != body.end()) {
      if (*found != line) {
        *found = line;
        report.changed.push_back(name + ": MD5 corrected");
      }
      continue;
    }
    auto at = std::lower_bound(
        body.begin(), body.end(), name,
        [&](const std::string& l, const std::string& key) { return keyOf(l) < key; });
    body.insert(at, line);
    report.changed.push_back(name + ": line added");
  }
  if (report.changed.empty()) return report;
  std::error_code error;
  std::filesystem::create_directories(overlayDepot, error);
  auto temporary = overlay;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary);
    out << head;
    for (const auto& line : body) out << line << '\n';
    if (!out) {
      report.error = "could not write " + temporary.string();
      return report;
    }
  }
  std::filesystem::rename(temporary, overlay, error);
  if (error) report.error = error.message();
  return report;
}

}  // namespace rr3::gamefiles
