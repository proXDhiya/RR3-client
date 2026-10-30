// The player's token for the server, renewed when it expires (an access token lasts minutes): the
// profile's refresh token is traded at the server's Keycloak for a new pair, which is kept in the
// profile for the next start. Shared by the bridge and the save sync; safe from any thread.
#pragma once

#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>

#include "platform/Http.h"

namespace rr3::bridge {

class TokenSource {
 public:
  using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&, std::string& why)>;
  // serverFile: the profile's server.json, updated with every renewed pair (empty: not kept)
  TokenSource(std::string server, std::string access, std::string refresh, Http http,
              std::filesystem::path serverFile = {});
  std::string access() const;
  // a new token from the refresh token; false when the player has to sign in again
  bool renew();

 private:
  std::string server_;
  mutable std::mutex lock_;
  std::string access_;
  std::string refresh_;
  Http http_;
  std::filesystem::path serverFile_;
};

}  // namespace rr3::bridge
