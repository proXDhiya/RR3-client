#include <gtest/gtest.h>

#include "gamefiles/TestApk.h"
#include "gamefiles/infrastructure/ZipArchive.h"

namespace rr3::gamefiles {
namespace {

test::Bytes bytes(const std::string& s) { return {s.begin(), s.end()}; }

TEST(ZipArchive, ListsAndReadsStoredAndDeflatedEntries) {
  auto archive =
      ZipArchive::fromBytes(test::zip({{"plain.txt", bytes("stored as is"), false},
                                       {"lib/a.so", bytes(std::string(5000, 'x')), true}}));
  ASSERT_TRUE(archive.has_value());
  EXPECT_TRUE(archive->has("plain.txt"));
  EXPECT_TRUE(archive->has("lib/a.so"));
  EXPECT_FALSE(archive->has("lib"));
  EXPECT_EQ(archive->read("plain.txt"), bytes("stored as is"));
  EXPECT_EQ(archive->read("lib/a.so"), bytes(std::string(5000, 'x')));
  EXPECT_FALSE(archive->read("absent").has_value());
}

TEST(ZipArchive, RefusesWhatIsNotAZip) {
  EXPECT_FALSE(ZipArchive::fromBytes({}).has_value());
  EXPECT_FALSE(ZipArchive::fromBytes(bytes(std::string(100, 'a'))).has_value());
}

TEST(ZipArchive, SurvivesACutArchive) {
  auto whole = test::zip({{"a", bytes("hello"), true}, {"b", bytes("world"), false}});
  for (std::size_t cut = 0; cut < whole.size(); ++cut) {
    test::Bytes part(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(cut));
    auto archive = ZipArchive::fromBytes(part);
    if (archive.has_value()) {
      auto a = archive->read("a");
      EXPECT_TRUE(!a.has_value() || *a == bytes("hello")) << cut;
    }
  }
}

TEST(ZipArchive, OpensAFile) {
  test::TempFolder folder;
  test::write(folder.path() / "x.apk", test::zip({{"AndroidManifest.xml", bytes("m"), true}}));
  EXPECT_TRUE(ZipArchive::open(folder.path() / "x.apk").has_value());
  EXPECT_FALSE(ZipArchive::open(folder.path() / "absent.apk").has_value());
}

}  // namespace
}  // namespace rr3::gamefiles
