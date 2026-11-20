#include "bridge/TokenSource.h"

#include <nlohmann/json.hpp>
#include <utility>

#include "bridge/Jwt.h"

namespace rr3::bridge {
namespace {

constexpr int kOk = 200;

std::string encoded(const std::string& value) {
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

nlohmann::json jsonOf(const std::optional<platform::HttpReply>& reply) {
  if (!reply || reply->status != kOk) return nlohmann::json::object();
  auto data = nlohmann::json::parse(reply->body.begin(), reply->body.end(), nullptr, false);
  return data.is_object() ? data : nlohmann::json::object();
}

}  // namespace

TokenSource::TokenSource(std::string server, std::string access, std::string refresh, Http http,
                         Keep keep)
    : server_(std::move(server)),
      access_(std::move(access)),
      refresh_(std::move(refresh)),
      http_(std::move(http)),
      keep_(std::move(keep)) {}

std::string TokenSource::access() const {
  std::lock_guard guard(lock_);
  return access_;
}

// the token endpoint of the refresh token's issuer; empty when the issuer is not on the server
std::string TokenSource::tokenEndpoint() {
  if (!tokenEndpoint_.empty()) return tokenEndpoint_;
  auto issuer = claimOf(refresh_, "iss");
  if (!issuer.starts_with(server_ + "/")) return {};
  platform::HttpRequest request;
  request.url = issuer + "/.well-known/openid-configuration";
  std::string why;
  auto endpoint = jsonOf(http_(request, why)).value("token_endpoint", "");
  if (endpoint.starts_with(server_ + "/")) tokenEndpoint_ = endpoint;
  return tokenEndpoint_;
}

bool TokenSource::renew() {
  std::lock_guard guard(lock_);
  if (refresh_.empty()) return false;
  auto endpoint = tokenEndpoint();
  if (endpoint.empty()) return false;
  platform::HttpRequest request;
  request.method = "POST";
  request.url = endpoint;
  request.headers = {{"Content-Type", "application/x-www-form-urlencoded"},
                     {"Accept", "application/json"}};
  auto body = "grant_type=refresh_token&client_id=rr3-client&refresh_token=" + encoded(refresh_);
  request.body.assign(body.begin(), body.end());
  std::string why;
  auto data = jsonOf(http_(request, why));
  if (!data.contains("access_token")) return false;
  access_ = data.value("access_token", "");
  auto renewed = data.value("refresh_token", refresh_);
  if (renewed != refresh_ && keep_) keep_(renewed);
  refresh_ = renewed;
  return true;
}

}  // namespace rr3::bridge
