#include "launcher/domain/Profile.h"

#include <cctype>

namespace rr3::launcher {

bool validProfileName(const std::string& name) {
  constexpr std::size_t kLongest = 32;
  if (name.empty() || name.size() > kLongest) return false;
  for (unsigned char c : name) {
    if (std::isalnum(c) == 0 && c != '-' && c != '_') return false;
  }
  return true;
}

std::string normalServer(std::string address) {
  while (!address.empty() && std::isspace(static_cast<unsigned char>(address.back())) != 0) address.pop_back();
  while (!address.empty() && std::isspace(static_cast<unsigned char>(address.front())) != 0) address.erase(0, 1);
  if (address.find("://") == std::string::npos) address = "https://" + address;
  if (!address.starts_with("http://") && !address.starts_with("https://")) return {};
  while (address.size() > 8 && address.back() == '/') address.pop_back();
  auto host = address.substr(address.find("://") + 3);
  if (host.empty() || host.find_first_of(" \t") != std::string::npos) return {};
  return address;
}

}  // namespace rr3::launcher
