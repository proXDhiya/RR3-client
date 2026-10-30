// A profile's save in step with the server (the master), against a server kept in memory.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "saves/application/SaveSync.h"

namespace {

using namespace rr3::saves;
using rr3::platform::HttpReply;
using rr3::platform::HttpRequest;

struct FakeServer {
  Bytes save;
  std::int64_t revision = 0;
  int puts = 0;
  std::optional<HttpReply> operator()(const HttpRequest& r, std::string&) {
    if (r.method == "GET") {
      if (revision == 0) return HttpReply{404, {}, {}};
      return HttpReply{200, {{"X-Save-Revision", std::to_string(revision)}}, save};
    }
    ++puts;
    std::int64_t base = -1;
    for (const auto& [k, v] : r.headers) {
      if (k == "X-Base-Revision") base = std::stoll(v);
    }
    if (base != revision) {
      auto body = nlohmann::json{{"revision", revision}}.dump();
      return HttpReply{409, {}, Bytes(body.begin(), body.end())};
    }
    save = r.body;
    ++revision;
    auto body = nlohmann::json{{"revision", revision}}.dump();
    return HttpReply{200, {}, Bytes(body.begin(), body.end())};
  }
};

std::filesystem::path freshProfile(const std::string& name) {
  auto p = std::filesystem::temp_directory_path() / ("rr3-save-" + name);
  std::filesystem::remove_all(p);
  std::filesystem::create_directories(p / "overlay" / "doc");
  std::filesystem::create_directories(p / "overlay" / ".depot");
  return p;
}

void write(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file) << text;
}

std::string read(const std::filesystem::path& file) {
  std::ifstream in(file);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

TEST(SaveSet, OnlyProgressFiles) {
  EXPECT_TRUE(isProgress("overlay/doc/profile.dat"));
  EXPECT_TRUE(isProgress("overlay/.depot/sv.2.dat.bak"));
  EXPECT_TRUE(isProgress("overlay/.depot/CC_Data/12"));
  EXPECT_TRUE(isProgress("internal/shared_prefs/x.json"));
  EXPECT_FALSE(isProgress("overlay/.depot/CC_Data/cc_webbrowser_loading_0.png"));
  EXPECT_FALSE(isProgress("overlay/.depot/asset_list_base.txtCache.txt"));
  EXPECT_FALSE(isProgress("overlay/apk/res/dataoffsets.txt"));
  EXPECT_FALSE(isProgress("overlay/doc/../../x"));
}

TEST(SaveSet, PackThenUnpack) {
  Files files{{"overlay/doc/a", {1, 2, 3}}, {"internal/files/b", {}}};
  EXPECT_EQ(unpack(pack(files)), files);
  EXPECT_FALSE(unpack(Bytes{1, 2, 3}));
  EXPECT_FALSE(unpack(pack({{"overlay/apk/res/x", {1}}}))) << "never a file outside the progress";
}

TEST(SaveSync, UploadThenUnchangedThenDownloadElsewhere) {
  FakeServer server;
  auto http = [&server](const HttpRequest& r, std::string& why) { return server(r, why); };
  auto a = freshProfile("a");
  write(a / "overlay/doc/career.dat", "level 7");
  write(a / "overlay/apk/res/big.txt", "game data");
  SaveSync first(a, {"http://x", "14.0.1", "t", {}, {}}, http, [](const std::string&) {});
  first.atStart();
  EXPECT_EQ(first.upload(), SaveSync::Upload::Done);
  EXPECT_EQ(server.revision, 1);
  EXPECT_EQ(first.upload(), SaveSync::Upload::Unchanged);
  EXPECT_EQ(server.puts, 1);
  // a second PC signs in: revision 1 in place before the game starts
  auto b = freshProfile("b");
  SaveSync second(b, {"http://x", "14.0.1", "t", {}, {}}, http, [](const std::string&) {});
  second.atStart();
  EXPECT_EQ(read(b / "overlay/doc/career.dat"), "level 7");
  EXPECT_FALSE(std::filesystem::exists(b / "overlay/apk/res/big.txt"));
  EXPECT_EQ(second.revision(), 1);
}

TEST(SaveSync, StaleUploadTakesTheNewerAtTheNextStart) {
  FakeServer server;
  auto http = [&server](const HttpRequest& r, std::string& why) { return server(r, why); };
  auto a = freshProfile("stale-a");
  auto b = freshProfile("stale-b");
  write(a / "overlay/doc/career.dat", "from a");
  SaveSync pcA(a, {"http://x", "14.0.1", "t", {}, {}}, http, [](const std::string&) {});
  pcA.atStart();
  SaveSync pcB(b, {"http://x", "14.0.1", "t", {}, {}}, http, [](const std::string&) {});
  pcB.atStart();
  write(b / "overlay/doc/career.dat", "from b");
  ASSERT_EQ(pcB.upload(), SaveSync::Upload::Done);  // revision 1 from B
  write(a / "overlay/doc/career.dat", "from a, later");
  std::string told;
  SaveSync pcA2(a, {"http://x", "14.0.1", "t", {}, {}}, http, [&told](const std::string& t) { told = t; });
  EXPECT_EQ(pcA2.upload(), SaveSync::Upload::Stale);
  EXPECT_NE(told.find("newer"), std::string::npos);
  EXPECT_EQ(pcA2.upload(), SaveSync::Upload::Stopped);
  SaveSync nextStart(a, {"http://x", "14.0.1", "t", {}, {}}, http, [](const std::string&) {});
  nextStart.atStart();
  EXPECT_EQ(read(a / "overlay/doc/career.dat"), "from b");
  EXPECT_EQ(nextStart.revision(), 1);
}

}  // namespace
