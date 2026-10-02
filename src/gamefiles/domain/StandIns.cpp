#include "gamefiles/domain/StandIns.h"

#include <algorithm>
#include <array>
#include <deque>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace rr3::gamefiles {
namespace {

constexpr std::array<const char*, 3> kTops{"Tracks/", "vehicles/", "audio/"};
constexpr std::array<const char*, 4> kOtherFormats{".atc.", ".dxt.", ".ptc.", ".ios."};
constexpr std::array<const char*, 8> kRoles{"_refl",      "_norm",      "_spec",  "_blur",
                                            "_branding",  "_inverted",  "_wheel", "_wheels"};
constexpr double kAlikeEnough = 0.6;
constexpr double kSameFolder = 0.3;
constexpr double kSisterFolder = 0.4;
constexpr double kSameParent = 0.15;
constexpr double kRoleDiffers = 0.2;

std::string baseName(const std::string& p) {
  auto at = p.rfind('/');
  return at == std::string::npos ? p : p.substr(at + 1);
}
std::string dirName(const std::string& p) {
  auto at = p.rfind('/');
  return at == std::string::npos ? std::string() : p.substr(0, at);
}
bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool repairable(const std::string& p) {
  bool top = std::any_of(kTops.begin(), kTops.end(), [&p](const char* t) { return p.starts_with(t); });
  bool other = std::any_of(kOtherFormats.begin(), kOtherFormats.end(), [&p](const char* f) { return contains(p, f); });
  return top && !other;
}

// what a file is: ".etc.dds.z", ".m3g", "_accel.decomp"
std::string kind(const std::string& name) {
  auto dot = name.find('.');
  std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
  std::string rest = dot == std::string::npos ? std::string() : name.substr(dot);
  for (const char* tail : {"_accel", "_decel", "_idle"}) {
    if (stem.ends_with(tail)) return tail + rest;
  }
  return rest;
}

double score(const std::string& want, const std::string& have) {
  auto a = baseName(want);
  auto b = baseName(have);
  double s = similarity(a, b);
  if (dirName(want) == dirName(have)) {
    s += kSameFolder;
  } else {
    s += kSisterFolder * similarity(baseName(dirName(want)), baseName(dirName(have)));
    if (dirName(dirName(want)) == dirName(dirName(have))) s += kSameParent;
  }
  for (const char* role : kRoles) {
    if (contains(a, role) != contains(b, role)) s -= kRoleDiffers;
  }
  return s;
}

std::vector<std::string> split(const std::string& p) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  for (;;) {
    auto end = p.find('/', start);
    parts.push_back(p.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos) return parts;
    start = end + 1;
  }
}

}  // namespace

double similarity(const std::string& a, const std::string& b) {
  if (a.empty() && b.empty()) return 1.0;
  std::unordered_map<char, std::vector<std::size_t>> b2j;
  for (std::size_t j = 0; j < b.size(); ++j) b2j[b[j]].push_back(j);
  auto longest = [&](std::size_t alo, std::size_t ahi, std::size_t blo, std::size_t bhi) {
    std::size_t besti = alo;
    std::size_t bestj = blo;
    std::size_t bestsize = 0;
    std::unordered_map<std::size_t, std::size_t> j2len;
    for (std::size_t i = alo; i < ahi; ++i) {
      std::unordered_map<std::size_t, std::size_t> next;
      auto found = b2j.find(a[i]);
      if (found != b2j.end()) {
        for (std::size_t j : found->second) {
          if (j < blo) continue;
          if (j >= bhi) break;
          auto prev = j > 0 && j2len.contains(j - 1) ? j2len[j - 1] : 0;
          auto k = prev + 1;
          next[j] = k;
          if (k > bestsize) {
            besti = i + 1 - k;
            bestj = j + 1 - k;
            bestsize = k;
          }
        }
      }
      j2len = std::move(next);
    }
    return std::tuple{besti, bestj, bestsize};
  };
  std::size_t matched = 0;
  std::deque<std::array<std::size_t, 4>> queue{{0, a.size(), 0, b.size()}};
  while (!queue.empty()) {
    auto [alo, ahi, blo, bhi] = queue.front();
    queue.pop_front();
    auto [i, j, k] = longest(alo, ahi, blo, bhi);
    if (k == 0) continue;
    matched += k;
    if (alo < i && blo < j) queue.push_back({alo, i, blo, j});
    if (i + k < ahi && j + k < bhi) queue.push_back({i + k, ahi, j + k, bhi});
  }
  return 2.0 * static_cast<double>(matched) / static_cast<double>(a.size() + b.size());
}

std::map<std::string, std::string> planStandIns(const std::map<std::string, std::string>& listed,
                                                const std::function<bool(const std::string&)>& exists) {
  std::map<std::string, std::string> byMd5;
  std::map<std::tuple<std::string, std::string, std::string>, std::vector<std::string>> byArea;
  std::map<std::string, bool> present;
  for (const auto& [p, md5] : listed) {
    if (!repairable(p)) continue;
    bool here = exists(p);
    present[p] = here;
    if (!here) continue;
    byMd5.emplace(md5, p);
    auto parts = split(p);
    if (parts.size() < 2) continue;
    byArea[{parts[0], parts[1], kind(parts.back())}].push_back(p);
  }
  std::map<std::string, std::string> plan;
  for (const auto& [p, md5] : listed) {
    if (!repairable(p) || present[p]) continue;
    auto same = byMd5.find(md5);
    if (same != byMd5.end()) {
      plan[p] = same->second;
      continue;
    }
    auto parts = split(p);
    if (parts.size() < 2) continue;
    auto pool = byArea.find({parts[0], parts[1], kind(parts.back())});
    if (pool == byArea.end()) continue;
    const std::string* best = nullptr;
    double bestScore = 0;
    for (const auto& q : pool->second) {  // the first of equal scores, as max() keeps
      double s = score(p, q);
      if (best == nullptr || s > bestScore) {
        best = &q;
        bestScore = s;
      }
    }
    if (best != nullptr && bestScore >= kAlikeEnough) plan[p] = *best;
  }
  return plan;
}

}  // namespace rr3::gamefiles
