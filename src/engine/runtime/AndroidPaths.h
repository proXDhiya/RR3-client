// Where the game's Android paths are on the host. The game sees two folders of its own:
//   internal  /data/data/<package>/...  (also /data/user/0/<package>/...)  -> the profile's folder
//   external  /storage/emulated/0/Android/data/<package>/files/... (and /sdcard/...)
//             -> read from the overlay of the profile, else from the game data; written to the
//             overlay. A player file (a career's progress) is never read from the game data, so a
//             new career starts from zero even when the game data holds an old career's saves.
// Every other path is not there for the game. A path that climbs out of its folder with ".." is
// refused, so the game never reaches a host file outside these folders.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rr3::engine {

struct AndroidFolders {
  std::filesystem::path gameData;  // game/files: read only
  std::filesystem::path profile;   // the profile's own files: internal, and the overlay
  std::filesystem::path apk;       // the player's APK: /data/app/<package>/base.apk, read only
  // the graphics profile the game loads in place of its AndroidHigh.plist (AndroidLow, AndroidMid,
  // AndroidHigh, AndroidXtraHigh); empty: the game's own choice
  std::string quality;
  // whether a path of the profile ("overlay/<path below files>") is the player's own file: such a
  // file is never read from the game data. Empty: none is.
  std::function<bool(const std::string&)> isPlayerFile;
};

class AndroidPaths {
 public:
  explicit AndroidPaths(AndroidFolders folders) : folders_(std::move(folders)) {}

  // The guest path as Android resolves it: relative to the app's folder, aliases of the shared
  // storage and of the user's data folder made plain, "." and ".." folded.
  static std::string canonical(std::string_view guest);

  // The host path of a guest path, for reading or for writing, or nothing.
  std::optional<std::filesystem::path> host(std::string_view guest, bool forWriting) const;

  // Whether the guest path is a folder above the game's own (/storage, /data/data): they exist on a
  // phone, the game may create or test them, nothing of them is ever read.
  bool isAncestor(std::string_view guest) const;

  // The host folders a guest folder is listed from, the profile's overlay first, and whether an
  // entry of the game data's side is left out of the listing (a player file).
  std::vector<std::filesystem::path> listedFrom(std::string_view guest) const;
  bool hiddenFromGameData(std::string_view guestFolder, const std::string& name) const;

  const AndroidFolders& folders() const { return folders_; }

  static constexpr std::string_view kPackage = "com.ea.games.r3_row";

 private:
  AndroidFolders folders_;
  std::optional<std::filesystem::path> external(std::string_view guest) const;
  bool isPlayerFile(const std::filesystem::path& relative) const;
};

}  // namespace rr3::engine
