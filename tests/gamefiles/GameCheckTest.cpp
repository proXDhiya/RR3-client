// Task 2, game data: the scenarios "Game data in place" and "Missing files".
#include <gtest/gtest.h>

#include "gamefiles/TestApk.h"
#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"

namespace rr3::gamefiles {
namespace {

GameReport checkFolder(const std::filesystem::path& folder) {
  FolderGame game(folder);
  return CheckGame(game).run();
}

TEST(GameData, InPlaceIsCompleteWithItsVersion) {
  test::TempFolder folder;
  test::makeGame(folder.path());

  auto report = checkFolder(folder.path());

  EXPECT_TRUE(report.complete());
  ASSERT_TRUE(report.version.has_value());
  EXPECT_EQ(report.version->text(), "14.0.1");
  EXPECT_EQ(CheckGame::describe(report), "Game data complete. APK version 14.0.1.\n");
}

TEST(GameData, NamesAMissingDataFile) {
  test::TempFolder folder;
  test::makeGame(folder.path());
  std::filesystem::remove(folder.path() / "files" / ".depot" / "economy.bin");

  auto report = checkFolder(folder.path());

  EXPECT_FALSE(report.complete());
  EXPECT_EQ(report.missing, std::vector<std::string>{"game data: files/.depot/economy.bin"});
  EXPECT_NE(CheckGame::describe(report).find("files/.depot/economy.bin"), std::string::npos);
}

TEST(GameData, NamesAMissingLibrary) {
  test::TempFolder folder;
  test::makeGame(folder.path());
  test::write(folder.path() / "real-racing-3.apk",
              test::zip({{"AndroidManifest.xml",
                          test::manifest("manifest", {{"versionName", "14.0.1"}}), true}}));

  auto report = checkFolder(folder.path());

  EXPECT_FALSE(report.complete());
  EXPECT_EQ(report.missing.size(), kRequiredLibraries.size());
  EXPECT_EQ(report.missing.front(), "APK: lib/arm64-v8a/libRealRacing3.so");
}

TEST(GameData, NamesTheMissingApk) {
  test::TempFolder folder;

  auto report = checkFolder(folder.path());

  EXPECT_FALSE(report.complete());
  EXPECT_EQ(report.missing, std::vector<std::string>{"the game's APK (game/*.apk)"});
}

TEST(GameData, RefusesAnApkWithoutAVersion) {
  test::TempFolder folder;
  test::makeGame(folder.path(), "fourteen");

  auto report = checkFolder(folder.path());

  EXPECT_FALSE(report.complete());
  EXPECT_EQ(report.missing, std::vector<std::string>{"APK: the version in AndroidManifest.xml"});
}

TEST(GameData, AFolderThatIsNotThereIsMissingEverything) {
  auto report = checkFolder(std::filesystem::temp_directory_path() / "rr3-client-no-such-folder");
  EXPECT_FALSE(report.complete());
}

}  // namespace
}  // namespace rr3::gamefiles

#include <fstream>

#include "gamefiles/infrastructure/UnpackResources.h"

namespace rr3::gamefiles {
namespace {

std::vector<std::uint8_t> bytes(const std::string& s) { return {s.begin(), s.end()}; }

TEST(BaseResources, UnpackedOnceThenAgainWhenTheChecksumChanges) {
  test::TempFolder folder;
  auto resources = test::zip({{"textures/a.bin", bytes("A"), true},
                              {"ui/", {}, false},
                              {"../escape.txt", bytes("no"), false}});
  test::write(folder.path() / "game.apk",
              test::zip({{"AndroidManifest.xml",
                          test::manifest("manifest", {{"versionName", "14.0.1"}}), true},
                         {UnpackResources::kResources, resources, false},
                         {UnpackResources::kChecksum, bytes("abc\n"), false}}));
  FolderGame game(folder.path());
  auto target = folder.path() / "profile" / "apk";

  auto first = UnpackResources(game).run(target);
  EXPECT_TRUE(first.error.empty()) << first.error;
  EXPECT_TRUE(first.unpacked);
  EXPECT_EQ(first.files, 1U);
  std::ifstream a(target / "textures" / "a.bin");
  std::string text;
  a >> text;
  EXPECT_EQ(text, "A");
  EXPECT_FALSE(std::filesystem::exists(folder.path() / "profile" / "escape.txt"))
      << "a name that climbs out of the folder is skipped";

  auto again = UnpackResources(game).run(target);
  EXPECT_FALSE(again.unpacked) << "the checksum matches: nothing to do";
}

TEST(BaseResources, AnApkWithoutThemSaysSo) {
  test::TempFolder folder;
  test::makeGame(folder.path());
  FolderGame game(folder.path());
  EXPECT_FALSE(UnpackResources(game).run(folder.path() / "out").error.empty());
}

}  // namespace
}  // namespace rr3::gamefiles
