// A profile's account on its server: signed in through the server's Keycloak with the device flow (the
// player confirms in their own browser, the launcher embeds no web page), tokens refreshed, and the
// server asked which game versions it supports. HTTP is passed in, so this is tested without a server.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "platform/Http.h"

namespace rr3::launcher {

using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&, std::string& why)>;

struct DeviceCode {
  std::string deviceCode;
  std::string userCode;
  std::string verificationUrl;  // with the code in it: the page the player opens
  int interval = 5;             // seconds between two polls
  int expiresIn = 600;
};

struct Tokens {
  std::string access;
  std::string refresh;
};

struct Pending {};      // the player has not confirmed yet
struct SlowDown {};     // poll less often
struct Failed {
  std::string why;
};
using PollResult = std::variant<Tokens, Pending, SlowDown, Failed>;

class Accounts {
 public:
  explicit Accounts(Http http) : http_(std::move(http)) {}

  // server: the server's address, http(s)://host[:port]
  std::variant<DeviceCode, Failed> startSignIn(const std::string& server) const;
  PollResult poll(const std::string& server, const std::string& deviceCode) const;
  std::variant<Tokens, Failed> refresh(const std::string& server, const std::string& refreshToken) const;
  // the APK versions the server supports; none when it cannot be asked
  std::optional<std::vector<std::string>> supportedVersions(const std::string& server, std::string& why) const;

  static constexpr const char* kClient = "rr3-client";
  static std::string realm(const std::string& server) { return server + "/auth/realms/rr3/protocol/openid-connect"; }

 private:
  Http http_;
  std::optional<platform::HttpReply> form(const std::string& url, const std::string& body, std::string& why) const;
};

// application/x-www-form-urlencoded value
std::string formEncode(const std::string& value);

}  // namespace rr3::launcher
