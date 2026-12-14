// The desktop's secret store for the careers' sign-in tokens (the Secret Service keyring on Linux).
// A token is found by its server and its career. Without a keyring, a file only the player can read
// stands in, and inKeyring() says so, so the launcher can tell the player.
#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace rr3::platform {

struct SecretKey {
  std::string server;  // http(s)://host[:port]
  std::string career;  // the career's name
};

class Secrets {
 public:
  virtual ~Secrets() = default;
  // false when it could not be kept
  virtual bool store(const SecretKey& key, const std::string& secret) = 0;
  virtual std::optional<std::string> find(const SecretKey& key) const = 0;
  virtual void erase(const SecretKey& key) = 0;
  // true: the desktop's keyring. false: the file only the player can read
  virtual bool inKeyring() const = 0;
};

// the keyring, or the file in fallbackFolder when this desktop has none
std::unique_ptr<Secrets> secrets(const std::filesystem::path& fallbackFolder);

}  // namespace rr3::platform
