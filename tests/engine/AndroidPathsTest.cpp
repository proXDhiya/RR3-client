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
  AndroidPaths paths{
      {root.path() / "game" / "files", root.path() / "profile", root.path() / "game" / "rr3.apk"}};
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

TEST_F(Paths, NothingOutsideTheTwoFolders) {
  for (const char* path : {"/etc/passwd", "/proc/self/maps", "/data/data/com.other.app/files/a",
                           "/data/data/com.ea.games.r3_row/../../../etc/passwd",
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
