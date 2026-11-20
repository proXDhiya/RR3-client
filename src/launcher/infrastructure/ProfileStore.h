// Profiles on disk: <data>/profiles/<name>/server.json (address, user, tokens; readable by the player
// only), and the launcher's settings in <config>/launcher.json.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "launcher/application/Accounts.h"
#include "launcher/domain/Profile.h"

namespace rr3::launcher {

class ProfileStore {
 public:
  ProfileStore(std::filesystem::path profiles, std::filesystem::path settingsFile);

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
  bool remove(const std::string& name);  // the profile's folder, its save copy and overlay with it

  LaunchSettings settings() const;
  void save(const LaunchSettings& settings) const;

 private:
  std::filesystem::path profiles_;
  std::filesystem::path settingsFile_;
};

}  // namespace rr3::launcher
