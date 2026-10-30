#include "bridge/ServerBridge.h"

#include <utility>

namespace rr3::bridge {
namespace {

constexpr int kUnauthorized = 401;

}  // namespace

std::string pathOf(const std::string& url) {
  auto scheme = url.find("://");
  auto start = url.find('/', scheme == std::string::npos ? 0 : scheme + 3);
  if (start == std::string::npos) return "/";
  auto end = url.find_first_of("?#", start);
  auto path = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  while (path.size() > 1 && path[1] == '/') path.erase(0, 1);  // the game writes "//assetman/..."
  return path;
}

std::string hostOf(const std::string& url) {
  auto scheme = url.find("://");
  auto start = scheme == std::string::npos ? 0 : scheme + 3;
  auto end = url.find_first_of(":/", start);
  return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

ServerBridge::ServerBridge(ServerSettings settings, Http http, offline::OfflineServer& offline, Log log,
                           std::shared_ptr<TokenSource> tokens)
    : settings_(std::move(settings)),
      http_(std::move(http)),
      offline_(offline),
      log_(std::move(log)),
      tokens_(std::move(tokens)) {}

std::optional<offline::Response> ServerBridge::handle(const std::string& method, const std::string& url,
                                                      std::span<const std::uint8_t> body) {
  auto path = pathOf(url);
  if (path != "/CC_Sync.php" && path != "/time") return std::nullopt;  // every other host stays closed
  if (online_) {
    platform::HttpRequest request;
    request.method = method.empty() ? "POST" : method;
    request.url = settings_.url + "/" + settings_.apkVersion + path;
    auto token = [this] { return tokens_ ? tokens_->access() : settings_.token; };
    request.headers = {{"Authorization", "Bearer " + token()}, {"Content-Type", "application/octet-stream"}};
    request.body.assign(body.begin(), body.end());
    std::string why;
    auto reply = http_(request, why);
    // an expired token: renewed once, then the same request again
    if (reply && reply->status == kUnauthorized && tokens_ && tokens_->renew()) {
      request.headers[0].second = "Bearer " + token();
      reply = http_(request, why);
    }
    if (reply && reply->status != kUnauthorized) {
      return offline::Response{reply->status, std::move(reply->headers), std::move(reply->body)};
    }
    online_ = false;
    log_(reply ? "the server refused the player's token: playing offline"
               : "the server cannot be reached (" + why + "): playing offline");
  }
  return offline_.handle(method, url, body);
}

}  // namespace rr3::bridge
