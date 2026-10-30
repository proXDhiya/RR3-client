// The launcher's accounts: Keycloak's device sign-in, refresh, the server's versions, and profiles on disk.
#include <gtest/gtest.h>

#include <filesystem>
#include <nlohmann/json.hpp>

#include "launcher/application/Accounts.h"
#include "launcher/infrastructure/ProfileStore.h"

namespace {

using namespace rr3::launcher;
using rr3::platform::HttpReply;
using rr3::platform::HttpRequest;

HttpReply json(int status, const nlohmann::json& body) {
  auto text = body.dump();
  return {status, {}, std::vector<std::uint8_t>(text.begin(), text.end())};
}

TEST(Accounts, DeviceSignIn) {
  int polls = 0;
  std::vector<HttpRequest> seen;
  Accounts accounts([&](const HttpRequest& r, std::string&) -> std::optional<HttpReply> {
    seen.push_back(r);
    if (r.url.ends_with("/auth/device")) {
      return json(200, {{"device_code", "dev"}, {"user_code", "ABCD-EFGH"},
                        {"verification_uri_complete", "http://s/auth/realms/rr3/device?user_code=ABCD-EFGH"},
                        {"interval", 5}, {"expires_in", 600}});
    }
    if (++polls < 2) return json(400, {{"error", "authorization_pending"}});
    return json(200, {{"access_token", "a"}, {"refresh_token", "r"}});
  });
  auto start = accounts.startSignIn("http://s");
  ASSERT_TRUE(std::holds_alternative<DeviceCode>(start));
  EXPECT_EQ(std::get<DeviceCode>(start).userCode, "ABCD-EFGH");
  EXPECT_EQ(seen[0].url, "http://s/auth/realms/rr3/protocol/openid-connect/auth/device");
  EXPECT_EQ(std::string(seen[0].body.begin(), seen[0].body.end()), "client_id=rr3-client");
  EXPECT_TRUE(std::holds_alternative<Pending>(accounts.poll("http://s", "dev")));
  auto done = accounts.poll("http://s", "dev");
  ASSERT_TRUE(std::holds_alternative<Tokens>(done));
  EXPECT_EQ(std::get<Tokens>(done).refresh, "r");
  auto body = std::string(seen.back().body.begin(), seen.back().body.end());
  EXPECT_NE(body.find("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code"), std::string::npos);
}

TEST(Accounts, RefusedAndUnreachable) {
  Accounts refused([](const HttpRequest&, std::string&) { return std::optional(json(400, {{"error", "access_denied"}})); });
  EXPECT_TRUE(std::holds_alternative<Failed>(refused.poll("http://s", "dev")));
  Accounts down([](const HttpRequest&, std::string& why) {
    why = "connection refused";
    return std::optional<HttpReply>();
  });
  auto start = down.startSignIn("http://s");
  ASSERT_TRUE(std::holds_alternative<Failed>(start));
  EXPECT_NE(std::get<Failed>(start).why.find("connection refused"), std::string::npos);
  std::string why;
  EXPECT_FALSE(down.supportedVersions("http://s", why));
}

TEST(Accounts, ServerVersions) {
  Accounts accounts([](const HttpRequest& r, std::string&) {
    EXPECT_EQ(r.url, "http://s/versions");
    return std::optional(json(200, {{"supported", {"14.0.1", "13.5.0"}}}));
  });
  std::string why;
  auto versions = accounts.supportedVersions("http://s", why);
  ASSERT_TRUE(versions);
  EXPECT_EQ(*versions, (std::vector<std::string>{"14.0.1", "13.5.0"}));
}

TEST(Profiles, NamesAndServers) {
  EXPECT_TRUE(validProfileName("dhiya_2"));
  EXPECT_FALSE(validProfileName("../x"));
  EXPECT_FALSE(validProfileName(""));
  EXPECT_EQ(normalServer(" rr3.example.org/ "), "https://rr3.example.org");
  EXPECT_EQ(normalServer("http://192.168.1.5:8080"), "http://192.168.1.5:8080");
  EXPECT_EQ(normalServer("ftp://x"), "");
}

TEST(Profiles, StoredWithTokensOnlyForThePlayer) {
  auto root = std::filesystem::temp_directory_path() / "rr3-profile-store";
  std::filesystem::remove_all(root);
  ProfileStore store(root / "profiles", root / "launcher.json");
  std::string why;
  ASSERT_TRUE(store.create("home", "http://192.168.1.5:8080", why)) << why;
  EXPECT_FALSE(store.create("home", "", why));
  ASSERT_TRUE(store.create("offline", "", why));
  store.signIn("home", "dhiya", {"access", "refresh"});
  auto list = store.list();
  ASSERT_EQ(list.size(), 2U);
  EXPECT_TRUE(list[0].signedIn);
  EXPECT_EQ(list[0].server, "http://192.168.1.5:8080");
  EXPECT_EQ(store.refreshToken("home"), "refresh");
  auto perms = std::filesystem::status(root / "profiles" / "home" / "server.json").permissions();
  EXPECT_EQ(perms & (std::filesystem::perms::group_all | std::filesystem::perms::others_all), std::filesystem::perms::none);
  store.signOut("home");
  EXPECT_FALSE(store.refreshToken("home"));
  auto s = store.settings();
  s.fpsCap = 144;
  s.gameFolder = "/games/rr3";
  store.save(s);
  EXPECT_EQ(store.settings().fpsCap, 144);
  EXPECT_TRUE(store.remove("offline"));
  EXPECT_EQ(store.list().size(), 1U);
}

}  // namespace
