// Task 3: what the client prepares before the game starts, as the reference does.
#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>

#include "gamefiles/TestApk.h"
#include "gamefiles/infrastructure/AssetCache.h"
#include "gamefiles/infrastructure/Md5.h"
#include "gamefiles/infrastructure/Tweaks.h"

namespace rr3::gamefiles {
namespace {

std::string read(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void put(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

TEST(Md5, KnownDigests) {
  EXPECT_EQ(md5Hex({}), "d41d8cd98f00b204e9800998ecf8427e");
  std::string fox = "The quick brown fox jumps over the lazy dog";
  EXPECT_EQ(md5Hex({reinterpret_cast<const std::uint8_t*>(fox.data()), fox.size()}),  // NOLINT
            "9e107d9d372bb6826bd81d3542a419d6");
  std::string long64(1000, 'a');
  EXPECT_EQ(
      md5Hex({reinterpret_cast<const std::uint8_t*>(long64.data()), long64.size()}),  // NOLINT
      "cabe45dcc9ae5b66ba86600cca6b8ba8");
}

class Depot : public ::testing::Test {
 protected:
  test::TempFolder root;
  std::filesystem::path depot = root.path() / "game" / ".depot";
  std::filesystem::path overlay = root.path() / "overlay" / ".depot";
  std::string md5Of(const std::string& text) {
    return md5Hex({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});  // NOLINT
  }
};

TEST_F(Depot, CacheLinesOfUpdatedFilesAreCorrectedOrAdded) {
  put(depot / "a.bin", "new a");
  put(depot / "c.bin", "c");
  put(depot / "d.bin", "on disk but not as listed");
  put(depot / kAssetUpdates, "/a.bin\t" + md5Of("new a") + "\t1\t1\n/c.bin\t" + md5Of("c") +
                                 "\t1\t1\n/d.bin\t" + md5Of("listed") + "\t1\t1\n/gone.bin\t" +
                                 md5Of("gone") + "\t1\t1\n");
  put(depot / kAssetCache, "header\n/a.bin\t" + md5Of("old a") + "\n/b.bin\t" + md5Of("b") +
                               "\n/d.bin\t" + md5Of("old d") + "\n");

  auto report = repairAssetCache(depot, overlay);

  EXPECT_TRUE(report.error.empty());
  EXPECT_EQ(report.changed,
            (std::vector<std::string>{"/a.bin: MD5 corrected", "/c.bin: line added"}));
  EXPECT_EQ(read(overlay / kAssetCache), "header\n/a.bin\t" + md5Of("new a") + "\n/b.bin\t" +
                                             md5Of("b") + "\n/c.bin\t" + md5Of("c") + "\n/d.bin\t" +
                                             md5Of("old d") + "\n")
      << "sorted, and a file that differs from the list keeps its line";
  EXPECT_EQ(read(depot / kAssetCache).find(md5Of("new a")), std::string::npos)
      << "the game data stays";
  EXPECT_TRUE(repairAssetCache(depot, overlay).changed.empty()) << "nothing to do the second time";
}

TEST_F(Depot, ConsentTimeoutCopyKeepsTheOtherSettings) {
  put(depot / kCentralServices,
      R"({"csdk":{"gluCentralServices":{"consent":{"forceAgeGate":true}},"other":1}})");
  EXPECT_TRUE(writeTweaks(depot, overlay).empty());
  auto copy = nlohmann::json::parse(read(overlay / kCentralServices));
  EXPECT_EQ(copy["csdk"]["gluCentralServices"]["consent"]["timeoutMS"], kConsentTimeoutMs);
  EXPECT_EQ(copy["csdk"]["gluCentralServices"]["consent"]["forceAgeGate"], true);
  EXPECT_EQ(copy["csdk"]["other"], 1);

  put(depot / kCentralServices, "not json");
  std::filesystem::remove(overlay / kCentralServices);
  EXPECT_TRUE(writeTweaks(depot, overlay).empty());
  EXPECT_FALSE(std::filesystem::exists(overlay / kCentralServices)) << "the game keeps its own";
}

}  // namespace
}  // namespace rr3::gamefiles
