#include "launcher/infrastructure/ProfileStore.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace rr3::launcher {
namespace {

nlohmann::json readJson(const std::filesystem::path& file) {
  std::ifstream in(file);
  if (!in) return nlohmann::json::object();
  auto data = nlohmann::json::parse(in, nullptr, false);
  return data.is_object() ? data : nlohmann::json::object();
}

void writeJson(const std::filesystem::path& file, const nlohmann::json& data, bool secret) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  auto temporary = file;
  temporary += ".tmp";
  {
    std::ofstream out(temporary);
    out << data.dump(1);
  }
  if (secret) {
    std::filesystem::permissions(temporary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::replace, error);
  }
  std::filesystem::rename(temporary, file, error);
}

}  // namespace

ProfileStore::ProfileStore(std::filesystem::path profiles, std::filesystem::path settingsFile)
    : profiles_(std::move(profiles)), settingsFile_(std::move(settingsFile)) {}

std::vector<Profile> ProfileStore::list() const {
  std::vector<Profile> out;
  std::error_code error;
  for (const auto& entry : std::filesystem::directory_iterator(profiles_, error)) {
    if (!entry.is_directory()) continue;
    auto name = entry.path().filename().string();
    if (!validProfileName(name)) continue;
    auto data = readJson(entry.path() / "server.json");
    out.push_back({name, data.value("url", ""), data.value("user", ""), !data.value("token", "").empty()});
  }
  std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.name < b.name; });
  return out;
}

bool ProfileStore::create(const std::string& name, std::string& why) {
  if (!validProfileName(name)) {
    why = "a name has 1 to 32 letters, digits, '-' or '_'";
    return false;
  }
  auto folder = profiles_ / name;
  std::error_code error;
  if (std::filesystem::exists(folder, error)) {
    why = "a profile has this name already";
    return false;
  }
  std::filesystem::create_directories(folder, error);
  // a new career keeps only its own progress: it never takes the game data's old saves
  std::ofstream(folder / "own-progress").flush();
  return true;
}

bool ProfileStore::connect(const std::string& name, const std::string& server, std::string& why) {
  auto address = normalServer(server);
  if (address.empty()) {
    why = "not a server address";
    return false;
  }
  std::error_code error;
  if (!validProfileName(name) || !std::filesystem::is_directory(profiles_ / name, error)) {
    why = "no such career";
    return false;
  }
  writeJson(profiles_ / name / "server.json", {{"url", address}}, true);
  return true;
}

void ProfileStore::disconnect(const std::string& name) {
  if (!validProfileName(name)) return;
  std::error_code error;
  std::filesystem::remove(profiles_ / name / "server.json", error);
}

void ProfileStore::signIn(const std::string& name, const std::string& user, const Tokens& tokens) {
  auto file = profiles_ / name / "server.json";
  auto data = readJson(file);
  data["user"] = user;
  data["token"] = tokens.access;
  data["refresh"] = tokens.refresh;
  writeJson(file, data, true);
}

void ProfileStore::signOut(const std::string& name) {
  auto file = profiles_ / name / "server.json";
  auto data = readJson(file);
  data.erase("token");
  data.erase("refresh");
  writeJson(file, data, true);
}

std::optional<std::string> ProfileStore::refreshToken(const std::string& name) const {
  auto data = readJson(profiles_ / name / "server.json");
  auto token = data.value("refresh", "");
  if (token.empty()) return std::nullopt;
  return token;
}

bool ProfileStore::remove(const std::string& name) {
  if (!validProfileName(name)) return false;
  std::error_code error;
  return std::filesystem::remove_all(profiles_ / name, error) > 0;
}

LaunchSettings ProfileStore::settings() const {
  auto data = readJson(settingsFile_);
  LaunchSettings s;
  s.fpsCap = data.value("fps_cap", s.fpsCap);
  s.vsync = data.value("vsync", s.vsync);
  s.volume = std::clamp(data.value("volume", s.volume), 0, 100);
  s.mute = data.value("mute", s.mute);
  s.sessionsKept = std::clamp(data.value("sessions_kept", s.sessionsKept), 1, 200);
  s.gameFolder = data.value("game_folder", s.gameFolder);
  s.profile = data.value("profile", s.profile);
  return s;
}

void ProfileStore::save(const LaunchSettings& s) const {
  writeJson(settingsFile_,
            {{"fps_cap", s.fpsCap}, {"vsync", s.vsync}, {"volume", s.volume}, {"mute", s.mute},
             {"sessions_kept", s.sessionsKept}, {"game_folder", s.gameFolder}, {"profile", s.profile}},
            false);
}

}  // namespace rr3::launcher
