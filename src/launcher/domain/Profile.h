// A profile: one account on one server (or none: played offline), with its own save and overlay.
#pragma once

#include <string>

namespace rr3::launcher {

struct Profile {
  std::string name;
  std::string server;  // http(s)://host[:port]; empty: offline
  std::string user;    // the account's user name, as shown
  bool signedIn = false;
};

// a name usable as a folder: letters, digits, '-', '_', 1 to 32 characters
bool validProfileName(const std::string& name);
// the server address as the launcher keeps it: http(s)://, no trailing slash; empty when not one
std::string normalServer(std::string address);

struct LaunchSettings {
  int fpsCap = 0;  // 0: no cap; 30, 60, 120, 144
  bool vsync = false;
  int volume = 100;
  bool mute = false;
  int sessionsKept = 20;
  std::string gameFolder;  // the player's game data
  std::string profile;     // the profile played last
};

}  // namespace rr3::launcher
