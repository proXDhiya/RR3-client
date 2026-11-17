// Task 3, engine: the game's Android paths on the host, and nothing outside the client's folders.
#include <gtest/gtest.h>

#include <fstream>

#include "engine/runtime/AndroidPaths.h"
#include "gamefiles/TestApk.h"

namespace rr3::engine {
namespace {

class Paths : public ::testing::Test {
 protected:
  test::TempFolder root;
  AndroidPaths paths{{root.path() / "game" / "files",
                      root.path() / "profile",
                      root.path() / "game" / "rr3.apk",
                      {}, {}}};
};

TEST_F(Paths, TheAppsOwnFolderIsTheProfile) {
  EXPECT_EQ(paths.host("/data/data/com.ea.games.r3_row/files/save.dat", true),
            root.path() / "profile" / "internal" / "files" / "save.dat");
  EXPECT_EQ(paths.host("/data/user/0/com.ea.games.r3_row/cache", false),
            root.path() / "profile" / "internal" / "cache");
}

TEST_F(Paths, GameDataIsReadFromTheGameAndWrittenToTheOverlay) {
  const std::string data =
      "/storage/emulated/0/Android/data/com.ea.games.r3_row/files/.depot/data.bin";
  EXPECT_EQ(paths.host(data, false), root.path() / "game" / "files" / ".depot" / "data.bin");
  EXPECT_EQ(paths.host(data, true), root.path() / "profile" / "overlay" / ".depot" / "data.bin");

  std::filesystem::create_directories(root.path() / "profile" / "overlay" / ".depot");
  std::ofstream(root.path() / "profile" / "overlay" / ".depot" / "data.bin") << "changed";
  EXPECT_EQ(paths.host(data, false), root.path() / "profile" / "overlay" / ".depot" / "data.bin")
      << "a file the game wrote is read back from the overlay";
  EXPECT_EQ(paths.host("/sdcard/Android/data/com.ea.games.r3_row/files/x", false),
            root.path() / "game" / "files" / "x");
}

TEST(NewCareer, StartsFromZeroWhenTheGameDataHoldsAnOldCareer) {
  test::TempFolder root;
  auto depot = root.path() / "game" / "files" / ".depot";
  std::filesystem::create_directories(depot / "CC_Data");
  for (const char* name : {"player_profile.2.dat.bak", "game.bin"}) std::ofstream(depot / name) << "x";
  for (const char* name : {"0", "cc_automagic_const.js"}) std::ofstream(depot / "CC_Data" / name) << "x";
  AndroidPaths paths{{root.path() / "game" / "files", root.path() / "profile", {}, {},
                      [](const std::string& p) {
                        return p.ends_with(".2.dat.bak") || p.ends_with("CC_Data/0");
                      }}};
  const std::string files = "/storage/emulated/0/Android/data/com.ea.games.r3_row/files";
  EXPECT_EQ(paths.host(files + "/.depot/player_profile.2.dat.bak", false),
            root.path() / "profile" / "overlay" / ".depot" / "player_profile.2.dat.bak")
      << "an old career's save is never read";
  EXPECT_EQ(paths.host(files + "/.depot/game.bin", false), depot / "game.bin");
  EXPECT_TRUE(paths.hiddenFromGameData(files + "/.depot/CC_Data", "0"));
  EXPECT_FALSE(paths.hiddenFromGameData(files + "/.depot/CC_Data", "cc_automagic_const.js"));
  EXPECT_EQ(paths.listedFrom(files + "/.depot"), std::vector{depot});

  std::filesystem::create_directories(root.path() / "profile" / "overlay" / "made");
  EXPECT_EQ(paths.host(files + "/made", false), root.path() / "profile" / "overlay" / "made")
      << "a folder the game made in its overlay";
}

TEST_F(Paths, TheInstalledApkIsThePlayersApkReadOnly) {
  EXPECT_EQ(paths.host("/data/app/com.ea.games.r3_row/base.apk", false),
            root.path() / "game" / "rr3.apk");
  EXPECT_FALSE(paths.host("/data/app/com.ea.games.r3_row/base.apk", true).has_value());
  EXPECT_FALSE(paths.host("/data/app/com.ea.games.r3_row/other.apk", false).has_value());
}

TEST_F(Paths, FoldersAboveTheGamesOwnExistOnly) {
  for (const char* path : {"/", "/storage", "/storage/emulated/0/", "/data", "/data/data",
                           "/storage/emulated/0/Android/data/com.ea.games.r3_row"}) {
    EXPECT_TRUE(paths.isAncestor(path)) << path;
  }
  for (const char* path : {"/etc", "/storage/emulated/1", "/data/data/com.other",
                           "/data/data/com.ea.games.r3_row/files", "relative"}) {
    EXPECT_FALSE(paths.isAncestor(path)) << path;
  }
}

TEST_F(Paths, AliasesRelativePathsAndDevices) {
  EXPECT_EQ(AndroidPaths::canonical("files/a.dat"), "/data/data/com.ea.games.r3_row/files/a.dat");
  EXPECT_EQ(AndroidPaths::canonical("/sdcard/Android/x"), "/storage/emulated/0/Android/x");
  EXPECT_EQ(AndroidPaths::canonical("/storage/self/primary/y"), "/storage/emulated/0/y");
  EXPECT_EQ(AndroidPaths::canonical("/data/user/0/com.ea.games.r3_row/./a/../b"),
            "/data/data/com.ea.games.r3_row/b");
  EXPECT_EQ(paths.host("files/save.dat", true),
            root.path() / "profile" / "internal" / "files" / "save.dat");
  EXPECT_EQ(paths.host("/dev/urandom", false), std::filesystem::path("/dev/urandom"));
  EXPECT_EQ(paths.host("/proc/cpuinfo", false), std::filesystem::path("/proc/cpuinfo"));
  EXPECT_FALSE(paths.host("/proc/self/maps", false).has_value());
}

TEST_F(Paths, TheQualityProfileReplacesTheGamesHighOne) {
  AndroidPaths chosen{
      {root.path() / "game" / "files", root.path() / "profile", {}, "AndroidXtraHigh", {}}};
  EXPECT_EQ(
      chosen.host(
          "/storage/emulated/0/Android/data/com.ea.games.r3_row/files/.depot/eds/AndroidHigh.plist",
          false),
      root.path() / "game" / "files" / ".depot" / "eds" / "AndroidXtraHigh.plist");
  EXPECT_EQ(
      paths.host(
          "/storage/emulated/0/Android/data/com.ea.games.r3_row/files/.depot/eds/AndroidHigh.plist",
          false),
      root.path() / "game" / "files" / ".depot" / "eds" / "AndroidHigh.plist")
      << "no profile chosen: the game's own";
}

TEST_F(Paths, AFolderOfTheGameDataComesFromTheGameData) {
  std::filesystem::create_directories(root.path() / "profile" / "overlay" / "folder");
  std::filesystem::create_directories(root.path() / "game" / "files" / "folder");
  EXPECT_EQ(paths.host("/storage/emulated/0/Android/data/com.ea.games.r3_row/files/folder", false),
            root.path() / "game" / "files" / "folder");
}

TEST_F(Paths, NothingOutsideTheTwoFolders) {
  for (const char* path : {"/etc/passwd", "/proc/self/maps", "/data/data/com.other.app/files/a",
                           "/data/data/com.ea.games.r3_row/files/../../../../home",
                           "/storage/emulated/0/Android/data/com.ea.games.r3_row/files/../../x",
                           "/data/data/com.ea.games.r3_rowX/a", ""}) {
    EXPECT_FALSE(paths.host(path, true).has_value()) << path;
    EXPECT_FALSE(paths.host(path, false).has_value()) << path;
  }
  EXPECT_EQ(paths.host("/data/data/com.ea.games.r3_row/a/../b", true),
            root.path() / "profile" / "internal" / "b")
      << ".. inside the folder stays inside it";
}

}  // namespace
}  // namespace rr3::engine

#include "platform/Process.h"

namespace rr3::engine {
namespace {

TEST(OneGame, ACareerIsPlayedByOneGameAtATime) {
  test::TempFolder root;
  auto first = platform::lockFile(root.path() / "playing.lock");
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(platform::lockFile(root.path() / "playing.lock"), nullptr) << "a second game is refused";
  first.reset();
  EXPECT_NE(platform::lockFile(root.path() / "playing.lock"), nullptr) << "free again once the first ends";
}

}  // namespace
}  // namespace rr3::engine
