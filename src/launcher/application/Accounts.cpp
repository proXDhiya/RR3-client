#include "launcher/application/Accounts.h"

#include <nlohmann/json.hpp>

namespace rr3::launcher {
namespace {

constexpr int kOk = 200;

nlohmann::json jsonOf(const platform::HttpReply& reply) {
  auto data = nlohmann::json::parse(reply.body.begin(), reply.body.end(), nullptr, false);
  return data.is_object() ? data : nlohmann::json::object();
}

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

std::optional<platform::HttpReply> Accounts::form(const std::string& url, const std::string& body, std::string& why) const {
  platform::HttpRequest request;
  request.method = "POST";
  request.url = url;
  request.headers = {{"Content-Type", "application/x-www-form-urlencoded"}, {"Accept", "application/json"}};
  request.body.assign(body.begin(), body.end());
  return http_(request, why);
}

std::variant<DeviceCode, Failed> Accounts::startSignIn(const std::string& server) const {
  std::string why;
  auto reply = form(realm(server) + "/auth/device", "client_id=" + formEncode(kClient), why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("device_code")) {
    return Failed{"the server does not offer the sign-in (" + std::to_string(reply->status) + ")"};
  }
  DeviceCode code;
  code.deviceCode = data.value("device_code", "");
  code.userCode = data.value("user_code", "");
  code.verificationUrl = data.value("verification_uri_complete", data.value("verification_uri", ""));
  code.interval = data.value("interval", 5);
  code.expiresIn = data.value("expires_in", 600);
  return code;
}

PollResult Accounts::poll(const std::string& server, const std::string& deviceCode) const {
  std::string why;
  auto reply = form(realm(server) + "/token",
                    "grant_type=" + formEncode("urn:ietf:params:oauth:grant-type:device_code") +
                        "&client_id=" + formEncode(kClient) + "&device_code=" + formEncode(deviceCode),
                    why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status == kOk && data.contains("access_token")) {
    return Tokens{data.value("access_token", ""), data.value("refresh_token", "")};
  }
  auto error = data.value("error", "");
  if (error == "authorization_pending") return Pending{};
  if (error == "slow_down") return SlowDown{};
  if (error == "access_denied") return Failed{"the sign-in was refused"};
  if (error == "expired_token") return Failed{"the sign-in code expired: start again"};
  return Failed{"the sign-in failed (" + (error.empty() ? std::to_string(reply->status) : error) + ")"};
}

std::variant<Tokens, Failed> Accounts::refresh(const std::string& server, const std::string& refreshToken) const {
  std::string why;
  auto reply = form(realm(server) + "/token",
                    "grant_type=refresh_token&client_id=" + formEncode(kClient) + "&refresh_token=" + formEncode(refreshToken),
                    why);
  if (!reply) return Failed{"the server cannot be reached: " + why};
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("access_token")) return Failed{"signed out: sign in again"};
  return Tokens{data.value("access_token", ""), data.value("refresh_token", refreshToken)};
}

std::optional<std::vector<std::string>> Accounts::supportedVersions(const std::string& server, std::string& why) const {
  platform::HttpRequest request;
  request.url = server + "/versions";
  auto reply = http_(request, why);
  if (!reply) return std::nullopt;
  auto data = jsonOf(*reply);
  if (reply->status != kOk || !data.contains("supported") || !data["supported"].is_array()) {
    why = "the server did not say which versions it supports";
    return std::nullopt;
  }
  std::vector<std::string> out;
  for (const auto& v : data["supported"]) {
    if (v.is_string()) out.push_back(v.get<std::string>());
  }
  return out;
}

}  // namespace rr3::launcher
