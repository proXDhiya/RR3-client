#include "launcher/application/Accounts.h"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "bridge/Jwt.h"

namespace rr3::launcher {
namespace {

constexpr int kOk = 200;
constexpr int kNotFound = 404;
constexpr int kBadRequest = 400;
constexpr int kStateBytes = 32;
constexpr const char* kCallback = "/callback";

nlohmann::json jsonOf(const platform::HttpReply& reply) {
  auto data = nlohmann::json::parse(reply.body.begin(), reply.body.end(), nullptr, false);
  return data.is_object() ? data : nlohmann::json::object();
}

std::string page(const std::string& title, const std::string& text) {
  return "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>RR3 Launcher</title></head>"
         "<body "
         "style=\"font-family:sans-serif;background:#111;color:#eee;text-align:center;padding-top:"
         "15vh\">"
         "<h1>" +
         title + "</h1><p>" + text + "</p></body></html>";
}

std::string formDecode(const std::string& value) {
  std::string out;
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '+') {
      out.push_back(' ');
    } else if (value[i] == '%' && i + 2 < value.size() &&
               std::isxdigit(static_cast<unsigned char>(value[i + 1])) != 0 &&
               std::isxdigit(static_cast<unsigned char>(value[i + 2])) != 0) {
      out.push_back(static_cast<char>(std::stoi(value.substr(i + 1, 2), nullptr, 16)));
      i += 2;
    } else {
      out.push_back(value[i]);
    }
  }
  return out;
}

// the value of a query parameter of target, empty when it has none
std::string parameter(const std::string& target, const std::string& name) {
  auto query = target.find('?');
  if (query == std::string::npos) return {};
  std::size_t at = query + 1;
  while (at <= target.size()) {
    auto end = target.find('&', at);
    if (end == std::string::npos) end = target.size();
    auto pair = target.substr(at, end - at);
    auto equals = pair.find('=');
    if (formDecode(pair.substr(0, equals)) == name)
      return equals == std::string::npos ? "" : formDecode(pair.substr(equals + 1));
    at = end + 1;
  }
  return {};
}

std::string scope(bool keepSignedIn) { return keepSignedIn ? "openid offline_access" : "openid"; }

}  // namespace

std::string formEncode(const std::string& value) {
  static const char* const kHex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : value) {
    if (std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(kHex[c >> 4U]);
      out.push_back(kHex[c & 15U]);
    }
  }
  return out;
}

std::string authorizeUrl(const Endpoints& endpoints, const AuthorizeRequest& request) {
  auto url = endpoints.authorization +
             "?response_type=code&client_id=" + formEncode(Accounts::kClient) +
             "&redirect_uri=" + formEncode(request.redirect) +
             "&scope=" + formEncode(scope(request.keepSignedIn)) +
             "&state=" + formEncode(request.state) + "&nonce=" + formEncode(request.nonce) +
             "&code_challenge=" + formEncode(request.challenge) + "&code_challenge_method=S256";
  // always the server's own page: a browser still signed in (the dashboard, another player) never
  // picks the account for the player
  url += request.createAccount ? "&prompt=create" : "&prompt=login";
  return url;
}

std::variant<std::string, Failed> codeFromRedirect(const std::string& target,
                                                   const std::string& state) {
  if (state.empty() || parameter(target, "state") != state)
    return Failed{"the answer did not come from this sign-in"};
  auto error = parameter(target, "error");
  if (error == "access_denied") return Failed{"the sign-in was refused"};
  if (!error.empty()) return Failed{"the sign-in failed (" + error + ")"};
  auto code = parameter(target, "code");
  if (code.empty()) return Failed{"the server sent no sign-in code"};
  return code;
}

std::optional<platform::HttpReply> Accounts::form(const std::string& url, const std::string& body,
                                                  std::string& why) const {
  platform::HttpRequest request;
  request.method = "POST";
  request.url = url;
  request.headers = {{"Content-Type", "application/x-www-form-urlencoded"},
                     {"Accept", "application/json"}};
  request.body.assign(body.begin(), body.end());
  return http_(request, why);
}

std::variant<Endpoints, Failed> Accounts::endpoints(const std::string& server) const {
  platform::HttpRequest request;
  request.url = issuer(server) + "/.well-known/openid-configuration";
  std::string why;
  auto reply = http_(request, why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  Endpoints out{data.value("authorization_endpoint", ""), data.value("token_endpoint", ""),
                data.value("revocation_endpoint", ""),
                data.value("device_authorization_endpoint", "")};
  // the tokens never leave the server the player chose
  for (auto* endpoint : {&out.authorization, &out.token, &out.revocation, &out.device}) {
    if (!endpoint->empty() && !endpoint->starts_with(server + "/")) endpoint->clear();
  }
  if (reply->status != kOk || out.authorization.empty() || out.token.empty()) {
    return Failed{"the server does not offer the sign-in (" + std::to_string(reply->status) + ")"};
  }
  return out;
}

BrowserSignIn Accounts::browserSignIn(const Endpoints& endpoints, int port, bool keepSignedIn,
                                      bool createAccount) {
  BrowserSignIn out{endpoints, newPkce(), {}, {}};
  out.request = {"http://127.0.0.1:" + std::to_string(port) + kCallback,
                 out.pkce.challenge,
                 randomText(kStateBytes),
                 randomText(kStateBytes),
                 keepSignedIn,
                 createAccount};
  out.url = authorizeUrl(endpoints, out.request);
  return out;
}

std::variant<Tokens, Failed> Accounts::finishBrowserSignIn(
    const BrowserSignIn& signIn, platform::Loopback& listener,
    std::chrono::milliseconds timeout) const {
  auto deadline = std::chrono::steady_clock::now() + timeout;
  while (true) {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) return Failed{"the sign-in took too long: start again"};
    auto target = listener.next(left);
    if (!target) return Failed{"the sign-in took too long: start again"};
    if (target->substr(0, target->find('?')) != kCallback) {
      listener.answer(kNotFound, page("Not found", ""));
      continue;
    }
    auto code = codeFromRedirect(*target, signIn.request.state);
    if (const auto* failed = std::get_if<Failed>(&code)) {
      listener.answer(kBadRequest, page("Not signed in", "Go back to the launcher and try again."));
      return *failed;
    }
    listener.answer(kOk, page("Signed in", "You can close this tab and go back to the launcher."));
    return tokens(signIn.endpoints.token,
                  "grant_type=authorization_code&client_id=" + formEncode(kClient) +
                      "&code=" + formEncode(std::get<std::string>(code)) +
                      "&redirect_uri=" + formEncode(signIn.request.redirect) +
                      "&code_verifier=" + formEncode(signIn.pkce.verifier),
                  signIn.request.nonce);
  }
}

std::variant<Tokens, Failed> Accounts::tokens(const std::string& url, const std::string& body,
                                              const std::string& nonce) const {
  std::string why;
  auto reply = form(url, body, why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("access_token")) {
    auto error = data.value("error", "");
    return Failed{"the sign-in failed (" + (error.empty() ? std::to_string(reply->status) : error) +
                  ")"};
  }
  auto identity = data.value("id_token", "");
  if (!nonce.empty() && bridge::claimOf(identity, "nonce") != nonce)
    return Failed{"the server's answer was not for this sign-in"};
  auto user = bridge::claimOf(identity, "preferred_username");
  if (user.empty()) user = bridge::claimOf(data.value("access_token", ""), "preferred_username");
  return Tokens{data.value("access_token", ""), data.value("refresh_token", ""), user};
}

std::variant<DeviceCode, Failed> Accounts::startSignIn(const Endpoints& endpoints, const Pkce& pkce,
                                                       bool keepSignedIn) const {
  if (endpoints.device.empty()) return Failed{"the server does not offer the sign-in with a code"};
  std::string why;
  auto reply =
      form(endpoints.device,
           "client_id=" + formEncode(kClient) + "&scope=" + formEncode(scope(keepSignedIn)) +
               "&code_challenge=" + formEncode(pkce.challenge) + "&code_challenge_method=S256",
           why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("device_code")) {
    return Failed{"the server does not offer the sign-in (" + std::to_string(reply->status) + ")"};
  }
  DeviceCode code;
  code.deviceCode = data.value("device_code", "");
  code.userCode = data.value("user_code", "");
  code.verificationUrl =
      data.value("verification_uri_complete", data.value("verification_uri", ""));
  code.interval = data.value("interval", 5);
  code.expiresIn = data.value("expires_in", 600);
  return code;
}

PollResult Accounts::poll(const Endpoints& endpoints, const std::string& deviceCode,
                          const Pkce& pkce) const {
  std::string why;
  auto reply =
      form(endpoints.token,
           "grant_type=" + formEncode("urn:ietf:params:oauth:grant-type:device_code") +
               "&client_id=" + formEncode(kClient) + "&device_code=" + formEncode(deviceCode) +
               "&code_verifier=" + formEncode(pkce.verifier),
           why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status == kOk && data.contains("access_token")) {
    auto user = bridge::claimOf(data.value("id_token", ""), "preferred_username");
    return Tokens{data.value("access_token", ""), data.value("refresh_token", ""), user};
  }
  auto error = data.value("error", "");
  if (error == "authorization_pending") return Pending{};
  if (error == "slow_down") return SlowDown{};
  if (error == "access_denied") return Failed{"the sign-in was refused"};
  if (error == "expired_token") return Failed{"the sign-in code expired: start again"};
  return Failed{"the sign-in failed (" + (error.empty() ? std::to_string(reply->status) : error) +
                ")"};
}

std::variant<Tokens, Failed> Accounts::refresh(const Endpoints& endpoints,
                                               const std::string& refreshToken) const {
  std::string why;
  auto reply = form(endpoints.token,
                    "grant_type=refresh_token&client_id=" + formEncode(kClient) +
                        "&refresh_token=" + formEncode(refreshToken),
                    why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("access_token"))
    return Failed{"signed out: sign in again"};
  return Tokens{data.value("access_token", ""), data.value("refresh_token", refreshToken),
                bridge::claimOf(data.value("access_token", ""), "preferred_username")};
}

bool Accounts::revoke(const Endpoints& endpoints, const std::string& refreshToken) const {
  if (endpoints.revocation.empty()) return false;
  std::string why;
  auto reply = form(endpoints.revocation,
                    "client_id=" + formEncode(kClient) + "&token=" + formEncode(refreshToken) +
                        "&token_type_hint=refresh_token",
                    why);
  return reply && reply->status == kOk;
}

bool ServerInfo::supports(const std::string& version) const {
  return std::find(versions.begin(), versions.end(), version) != versions.end();
}

std::optional<ServerInfo> Accounts::serverInfo(const std::string& server, std::string& why) const {
  platform::HttpRequest request;
  request.url = server + "/versions";
  auto reply = http_(request, why);
  if (!reply) return std::nullopt;
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("supported") || !data["supported"].is_array()) {
    why = "this is not an RR3 server: it does not say which game versions it supports";
    return std::nullopt;
  }
  ServerInfo out;
  out.name =
      data.contains("name") && data["name"].is_string() ? data["name"].get<std::string>() : "";
  if (out.name.empty()) out.name = server.substr(server.find("://") + 3);
  for (const auto& v : data["supported"]) {
    if (v.is_string()) out.versions.push_back(v.get<std::string>());
  }
  return out;
}

}  // namespace rr3::launcher
