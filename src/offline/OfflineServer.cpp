#include "offline/OfflineServer.h"

#include <zlib.h>

#include <array>
#include <cstdio>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>

namespace rr3::offline {
namespace {

constexpr std::int64_t kOk = 200;
constexpr std::uint32_t kLargestId = 20000;
constexpr std::uint32_t kAchievements = 20;
constexpr std::size_t kSubHeader = 16;

std::uint32_t get32(std::span<const std::uint8_t> d, std::size_t at) {
  std::uint32_t v = 0;
  for (std::size_t i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(d[at + i]) << (8U * i);
  return v;
}
void put32(Bytes& out, std::uint32_t v) {
  for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8U * i)));
}

// the path of a URL: https://host:443/CC_Sync.php -> /CC_Sync.php (query left out)
std::string pathOf(const std::string& url) {
  auto scheme = url.find("://");
  auto start = url.find('/', scheme == std::string::npos ? 0 : scheme + 3);
  if (start == std::string::npos) return "/";
  auto end = url.find_first_of("?#", start);
  return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

}  // namespace

std::vector<SubSync> parseSubSyncs(std::span<const std::uint8_t> req) {
  auto chain = [&req](std::size_t start) -> std::optional<std::vector<SubSync>> {
    std::vector<SubSync> out;
    std::size_t i = start;
    while (i + kSubHeader <= req.size()) {
      auto id = get32(req, i);
      auto value = get32(req, i + 4);
      auto zero = get32(req, i + 8);
      auto n = get32(req, i + 12);
      if (zero != 0 || id < 1 || id >= kLargestId || i + kSubHeader + n > req.size()) return std::nullopt;
      out.push_back({id, value, Bytes(req.begin() + static_cast<std::ptrdiff_t>(i + kSubHeader),
                                      req.begin() + static_cast<std::ptrdiff_t>(i + kSubHeader + n))});
      i += kSubHeader + n;
    }
    if (i == req.size() && !out.empty()) return out;
    return std::nullopt;
  };
  for (std::size_t start = 0; start + kSubHeader <= req.size(); ++start) {
    if (auto found = chain(start)) return *found;
  }
  return {};
}

OfflineServer::OfflineServer(std::filesystem::path achievements, Clock clock, std::string playerId)
    : achievementsFile_(std::move(achievements)), clock_(std::move(clock)) {
  auto crc = crc32(0L, reinterpret_cast<const Bytef*>(playerId.data()), static_cast<uInt>(playerId.size()));
  member_ = static_cast<std::uint32_t>(crc & 0x7FFFFFFFU);
  if (member_ == 0) member_ = 1;
}

std::optional<Response> OfflineServer::handle(const std::string& method, const std::string& url,
                                              std::span<const std::uint8_t> body) {
  (void)method;
  auto path = pathOf(url);
  if (path == "/time") {
    // the game's ServerTimeManager reads this header with strtod: seconds since the epoch
    std::array<char, 32> now{};
    (void)std::snprintf(now.data(), now.size(), "%.6f", clock_());
    return Response{kOk, {{"Content-Type", "application/json"}, {"Content-Length", "0"}, {"X-Request-Start", now.data()}}, {}};
  }
  if (path != "/CC_Sync.php") return std::nullopt;
  auto request = unwrap(body);
  if (!request) return std::nullopt;
  // the legacy login block: result, server time, member id, developer flag, a value, device member,
  // "authenticator changed"
  Bytes reply;
  for (std::uint32_t v : {1U, static_cast<std::uint32_t>(clock_()), member_, 0U, 0U, member_, 0U}) put32(reply, v);
  for (const auto& sub : parseSubSyncs(*request)) {
    Bytes out = sub.id == kAchievements ? achievements(sub.data) : Bytes{};
    put32(reply, static_cast<std::uint32_t>(out.size()));
    reply.insert(reply.end(), out.begin(), out.end());
  }
  std::uint8_t key = 0;
  {
    std::lock_guard guard(lock_);
    key = key_;
    key_ = static_cast<std::uint8_t>(key_ * 5 + 17);
  }
  auto wrapped = wrap(reply, key);
  return Response{kOk,
                  {{"Content-Type", "application/octet-stream"}, {"Content-Length", std::to_string(wrapped.size())}},
                  std::move(wrapped)};
}

// sub-sync 20: request u32 0, u32 count, (u32 id, u32 value)...; reply u32 0, u32 count, u32 id...
// of every achievement the player has, so the game marks them unlocked once
Bytes OfflineServer::achievements(std::span<const std::uint8_t> data) {
  std::lock_guard guard(lock_);
  std::map<std::uint32_t, std::uint32_t> have;
  if (std::ifstream in(achievementsFile_); in) {
    auto kept = nlohmann::json::parse(in, nullptr, false);
    if (kept.is_object()) {
      for (const auto& [id, value] : kept.items()) have[static_cast<std::uint32_t>(std::stoul(id))] = value.get<std::uint32_t>();
    }
  }
  bool added = false;
  if (data.size() >= 8) {
    auto n = std::min<std::size_t>(get32(data, 4), (data.size() - 8) / 8);
    for (std::size_t i = 0; i < n; ++i) added |= have.emplace(get32(data, 8 + 8 * i), get32(data, 12 + 8 * i)).second;
  }
  if (added) {
    nlohmann::json kept = nlohmann::json::object();
    for (const auto& [id, value] : have) kept[std::to_string(id)] = value;
    std::error_code error;
    std::filesystem::create_directories(achievementsFile_.parent_path(), error);
    auto temporary = achievementsFile_;
    temporary += ".tmp";
    std::ofstream(temporary) << kept.dump(1);
    std::filesystem::rename(temporary, achievementsFile_, error);
  }
  Bytes out;
  put32(out, 0);
  put32(out, static_cast<std::uint32_t>(have.size()));
  for (const auto& [id, value] : have) put32(out, id);
  return out;
}

}  // namespace rr3::offline
