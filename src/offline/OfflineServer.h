// The game's online services answered on the player's own PC, so the game plays with no server at
// all: what the reference's local server answers by default. /time gives the PC's clock; CC_Sync.php
// gives the login block and every sub-sync's answer (empty is "nothing new", achievements are kept
// in the profile so they are confirmed once). Every other request is unreachable, as offline.
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "offline/Envelope.h"

namespace rr3::offline {

struct Response {
  std::int64_t status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
  Bytes body;
};

// the sub-syncs of a sync request: id, value, data; packed as id, value, 0, length, data to the end
struct SubSync {
  std::uint32_t id;
  std::uint32_t value;
  Bytes data;
};
std::vector<SubSync> parseSubSyncs(std::span<const std::uint8_t> request);

class OfflineServer {
 public:
  using Clock = std::function<double()>;  // seconds since the epoch
  // achievements: the file that keeps the player's confirmed achievements
  OfflineServer(std::filesystem::path achievements, Clock clock, std::string playerId = "rr3local");

  std::optional<Response> handle(const std::string& method, const std::string& url, std::span<const std::uint8_t> body);

  std::uint32_t memberId() const { return member_; }

 private:
  Bytes achievements(std::span<const std::uint8_t> request);

  std::filesystem::path achievementsFile_;
  Clock clock_;
  std::uint32_t member_;
  std::mutex lock_;
  std::uint8_t key_ = 0x5A;
};

}  // namespace rr3::offline
