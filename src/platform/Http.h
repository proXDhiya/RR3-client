// The PC's HTTP client, for the server bridge. http:// only for now (a server on this PC or the home
// network); https:// answers with the reason until the TLS library is part of the build.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace rr3::platform {

struct HttpReply {
  int status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
  std::vector<std::uint8_t> body;
};

struct HttpRequest {
  std::string method = "GET";
  std::string url;
  std::vector<std::pair<std::string, std::string>> headers;
  std::vector<std::uint8_t> body;
  std::chrono::milliseconds timeout{5000};
};

// the reply, or none with the reason when the server cannot be reached
std::optional<HttpReply> http(const HttpRequest& request, std::string& why);

}  // namespace rr3::platform
