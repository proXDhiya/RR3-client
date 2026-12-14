// Profiles on disk: <data>/profiles/<name>/server.json (the server's address and the account's name,
// readable by the player only), the refresh token in the desktop's keyring (platform Secrets), and
// the launcher's settings in <config>/launcher.json.
#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "launcher/application/Accounts.h"
#include "launcher/domain/Profile.h"
#include "platform/Secrets.h"

namespace rr3::launcher {

class ProfileStore {
 public:
  ProfileStore(std::filesystem::path profiles, std::filesystem::path settingsFile,
               std::shared_ptr<platform::Secrets> secrets);

  std::vector<Profile> list() const;
  // a new career plays offline
  bool create(const std::string& name, std::string& why);
  // the career on a server from now on (its address checked); its saves stay
  bool connect(const std::string& name, const std::string& server, std::string& why);
  // the career plays offline again: its server, account and token forgotten, its saves kept
  void disconnect(const std::string& name);
  void signIn(const std::string& name, const std::string& user, const Tokens& tokens);
  void signOut(const std::string& name);
  std::optional<std::string> refreshToken(const std::string& name) const;
  // a renewed refresh token over the old one
  void keepRefreshToken(const std::string& name, const std::string& refresh);
  // the tokens an older launcher left in server.json moved to the keyring; how many
  int moveTokensToKeyring();
  // false: the tokens are in a file only the player can read, this desktop has no keyring
  bool tokensInKeyring() const { return secrets_->inKeyring(); }
  bool remove(const std::string& name);  // the profile's folder, its save copy and overlay with it

  LaunchSettings settings() const;
  void save(const LaunchSettings& settings) const;

 private:
  std::filesystem::path profiles_;
  std::filesystem::path settingsFile_;
  std::shared_ptr<platform::Secrets> secrets_;

  std::string serverOf(const std::string& name) const;
};

}  // namespace rr3::launcher
