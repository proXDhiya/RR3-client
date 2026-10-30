// The PC's HTTP client, for the server bridge, the saves and the launcher: http:// (a server on this PC
// or the home network) and https:// (checked against the system's certificate authorities and the
// server's name).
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
