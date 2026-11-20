#include "bridge/Jwt.h"

#include <nlohmann/json.hpp>

namespace rr3::bridge {

std::optional<std::string> fromBase64Url(std::string_view text) {
  std::string out;
  unsigned bits = 0;
  int count = 0;
  for (char c : text) {
    int value = -1;
    if (c >= 'A' && c <= 'Z') value = c - 'A';
    if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
    if (c >= '0' && c <= '9') value = c - '0' + 52;
    if (c == '-') value = 62;
    if (c == '_') value = 63;
    if (value < 0) return std::nullopt;
    bits = (bits << 6U) | static_cast<unsigned>(value);
    count += 6;
    if (count >= 8) {
      count -= 8;
      out.push_back(static_cast<char>((bits >> static_cast<unsigned>(count)) & 0xFFU));
    }
  }
  return out;
}

std::string claimOf(const std::string& token, const std::string& name) {
  auto first = token.find('.');
  auto second = token.find('.', first == std::string::npos ? first : first + 1);
  if (first == std::string::npos || second == std::string::npos) return {};
  auto payload = fromBase64Url(std::string_view(token).substr(first + 1, second - first - 1));
  if (!payload) return {};
  auto data = nlohmann::json::parse(*payload, nullptr, false);
  if (!data.is_object() || !data.contains(name) || !data[name].is_string()) return {};
  return data[name].get<std::string>();
}

}  // namespace rr3::bridge
