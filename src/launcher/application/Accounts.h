// A career's account on its server, signed in with the server's own Keycloak pages (the launcher
// embeds no web page). The sign-in is the authorization code flow with PKCE in the player's
// browser, coming back to a listener on this PC (RFC 8252, RFC 7636), or the device flow with PKCE
// when there is no browser. Tokens are refreshed and revoked at sign-out, and the server is asked
// which game versions it supports. HTTP is passed in, so this is tested without a server.
#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "launcher/application/Pkce.h"
#include "platform/Http.h"
#include "platform/Loopback.h"

namespace rr3::launcher {

using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&,
                                                              std::string& why)>;

// the server's Keycloak, as its discovery document gives it
struct Endpoints {
  std::string authorization;
  std::string token;
  std::string revocation;
  std::string device;
};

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
  std::string user;  // the account's name, from the identity token
};

struct Pending {};   // the player has not confirmed yet
struct SlowDown {};  // poll less often
struct Failed {
  std::string why;
};
using PollResult = std::variant<Tokens, Pending, SlowDown, Failed>;

// what a server says of itself before a career is connected to it
struct ServerInfo {
  std::string name;                   // its own name, or its host when it gives none
  std::vector<std::string> versions;  // the APK versions it supports

  bool supports(const std::string& version) const;
};

// what the browser is sent to the server's sign-in page with
struct AuthorizeRequest {
  std::string redirect;  // http://127.0.0.1:<port>/callback
  std::string challenge;
  std::string state;
  std::string nonce;
  bool keepSignedIn =
      false;  // a refresh token that outlives the browser's session (offline_access)
  bool createAccount = false;  // the server's registration page instead
};

// one sign-in in the browser: the page to open and what the answer is checked with
struct BrowserSignIn {
  Endpoints endpoints;
  Pkce pkce;
  AuthorizeRequest request;
  std::string url;
};

class Accounts {
 public:
  explicit Accounts(Http http) : http_(std::move(http)) {}

  // server: the server's address, http(s)://host[:port]
  std::variant<Endpoints, Failed> endpoints(const std::string& server) const;

  // the browser sign-in: the page to open (port: the listener's), then the answer the browser
  // brings back to the listener, traded for tokens
  static BrowserSignIn browserSignIn(const Endpoints& endpoints, int port, bool keepSignedIn,
                                     bool createAccount);
  std::variant<Tokens, Failed> finishBrowserSignIn(const BrowserSignIn& signIn,
                                                   platform::Loopback& listener,
                                                   std::chrono::milliseconds timeout) const;

  // the device flow, the fallback without a browser on this PC
  std::variant<DeviceCode, Failed> startSignIn(const Endpoints& endpoints, const Pkce& pkce,
                                               bool keepSignedIn) const;
  PollResult poll(const Endpoints& endpoints, const std::string& deviceCode,
                  const Pkce& pkce) const;

  std::variant<Tokens, Failed> refresh(const Endpoints& endpoints,
                                       const std::string& refreshToken) const;
  // the refresh token revoked at the server; false when the server could not be told
  bool revoke(const Endpoints& endpoints, const std::string& refreshToken) const;
  // the server's name and the APK versions it supports; none when it cannot be asked
  std::optional<ServerInfo> serverInfo(const std::string& server, std::string& why) const;

  static constexpr const char* kClient = "rr3-client";
  // where an RR3-server keeps its Keycloak realm
  static std::string issuer(const std::string& server) { return server + "/auth/realms/rr3"; }

 private:
  Http http_;
  std::optional<platform::HttpReply> form(const std::string& url, const std::string& body,
                                          std::string& why) const;
  std::variant<Tokens, Failed> tokens(const std::string& url, const std::string& body,
                                      const std::string& nonce) const;
};

// application/x-www-form-urlencoded value
std::string formEncode(const std::string& value);
// the server's sign-in page for the request
std::string authorizeUrl(const Endpoints& endpoints, const AuthorizeRequest& request);
// the code the browser brought back to target (/callback?code=..&state=..), checked against the
// state
std::variant<std::string, Failed> codeFromRedirect(const std::string& target,
                                                   const std::string& state);

}  // namespace rr3::launcher
