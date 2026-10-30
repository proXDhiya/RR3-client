#include "bridge/TokenSource.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <utility>

namespace rr3::bridge {
namespace {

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

}  // namespace

TokenSource::TokenSource(std::string server, std::string access, std::string refresh, Http http,
                         std::filesystem::path serverFile)
    : server_(std::move(server)),
      access_(std::move(access)),
      refresh_(std::move(refresh)),
      http_(std::move(http)),
      serverFile_(std::move(serverFile)) {}

std::string TokenSource::access() const {
  std::lock_guard guard(lock_);
  return access_;
}

bool TokenSource::renew() {
  std::lock_guard guard(lock_);
  if (refresh_.empty()) return false;
  platform::HttpRequest request;
  request.method = "POST";
  request.url = server_ + "/auth/realms/rr3/protocol/openid-connect/token";
  request.headers = {{"Content-Type", "application/x-www-form-urlencoded"}};
  auto body = "grant_type=refresh_token&client_id=rr3-client&refresh_token=" + encoded(refresh_);
  request.body.assign(body.begin(), body.end());
  std::string why;
  auto reply = http_(request, why);
  if (!reply || reply->status != 200) return false;
  auto data = nlohmann::json::parse(reply->body.begin(), reply->body.end(), nullptr, false);
  if (!data.is_object() || !data.contains("access_token")) return false;
  access_ = data.value("access_token", "");
  refresh_ = data.value("refresh_token", refresh_);
  if (!serverFile_.empty()) {
    std::ifstream in(serverFile_);
    auto saved = nlohmann::json::parse(in, nullptr, false);
    if (saved.is_object()) {
      saved["token"] = access_;
      saved["refresh"] = refresh_;
      std::ofstream(serverFile_) << saved.dump(1);
    }
  }
  return true;
}

}  // namespace rr3::bridge
