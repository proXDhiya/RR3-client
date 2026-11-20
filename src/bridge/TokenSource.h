// The player's token for the server, renewed when it expires (an access token lasts minutes): the
// career's refresh token is traded at the server's Keycloak for a new pair. The Keycloak is the
// token's own issuer, found from the token and checked to be on the server. Every renewed refresh
// token is handed to keep() at once, so the next start has it. Shared by the bridge and the save
// sync; safe from any thread.
#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>

#include "platform/Http.h"

namespace rr3::bridge {

class TokenSource {
 public:
  using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&,
                                                                std::string& why)>;
  using Keep = std::function<void(const std::string& refresh)>;
  TokenSource(std::string server, std::string access, std::string refresh, Http http,
              Keep keep = {});
  std::string access() const;
  // a new token from the refresh token; false when the player has to sign in again
  bool renew();

 private:
  std::string server_;
  mutable std::mutex lock_;
  std::string access_;
  std::string refresh_;
  std::string tokenEndpoint_;
  Http http_;
  Keep keep_;

  std::string tokenEndpoint();
};

}  // namespace rr3::bridge
