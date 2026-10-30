// The server bridge: every online call of the game goes to the chosen RR3-server and nowhere else.
// CloudCell's sync (CC_Sync.php) and clock (/time) go to <server>/<apk version>/... with the player's
// token; the server's answer goes back to the game as it is. When the server cannot be reached, the
// game is answered by the offline server on this PC and keeps running; every other host stays closed.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "bridge/TokenSource.h"
#include "offline/OfflineServer.h"
#include "platform/Http.h"

namespace rr3::bridge {

struct ServerSettings {
  std::string url;         // http://host:port, no trailing slash
  std::string apkVersion;  // the game's version, the first part of every game route
  std::string token;       // the player's bearer token
  std::string refresh;     // its refresh token, to renew it
};

class ServerBridge {
 public:
  using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&, std::string& why)>;
  using Log = std::function<void(const std::string&)>;
  ServerBridge(ServerSettings settings, Http http, offline::OfflineServer& offline, Log log,
               std::shared_ptr<TokenSource> tokens = nullptr);

  std::optional<offline::Response> handle(const std::string& method, const std::string& url,
                                          std::span<const std::uint8_t> body);
  bool online() const { return online_; }

 private:
  ServerSettings settings_;
  Http http_;
  offline::OfflineServer& offline_;
  Log log_;
  std::atomic<bool> online_{true};
  std::shared_ptr<TokenSource> tokens_;
};

// the path of a game URL (https://0037-connect.cloudcell.com:443/CC_Sync.php -> /CC_Sync.php)
std::string pathOf(const std::string& url);
// the host of a URL (http://192.168.1.5:8080 -> 192.168.1.5)
std::string hostOf(const std::string& url);

}  // namespace rr3::bridge
