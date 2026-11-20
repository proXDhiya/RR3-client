// The server bridge: the game's online calls to the chosen server, with the token; offline when the
// server cannot be reached; every other host closed.
#include <gtest/gtest.h>

#include <filesystem>

#include "bridge/ServerBridge.h"

namespace {

using rr3::bridge::pathOf;
using rr3::bridge::ServerBridge;
using rr3::bridge::ServerSettings;
using rr3::platform::HttpReply;
using rr3::platform::HttpRequest;

rr3::offline::OfflineServer offlineServer() {
  return {std::filesystem::temp_directory_path() / "rr3-bridge-test.json", [] { return 1700000000.0; }};
}

TEST(ServerBridge, CloudCellCallGoesToTheServerWithTheToken) {
  auto offline = offlineServer();
  HttpRequest seen;
  ServerBridge bridge({"http://192.168.1.5:8080", "14.0.1", "abc", ""},
                      [&seen](const HttpRequest& r, std::string&) {
                        seen = r;
                        return std::optional<HttpReply>(HttpReply{200, {{"X-Request-Start", "1.5"}}, {1, 2, 3}});
                      },
                      offline, [](const std::string&) {});
  std::vector<std::uint8_t> body{9, 9};
  auto reply = bridge.handle("POST", "https://0037-connect.cloudcell.com:443/CC_Sync.php", body);
  ASSERT_TRUE(reply);
  EXPECT_EQ(seen.url, "http://192.168.1.5:8080/14.0.1/CC_Sync.php");
  EXPECT_EQ(seen.method, "POST");
  EXPECT_EQ(seen.body, body);
  bool token = false;
  for (const auto& [name, value] : seen.headers) token |= name == "Authorization" && value == "Bearer abc";
  EXPECT_TRUE(token);
  EXPECT_EQ(reply->status, 200);
  EXPECT_EQ(reply->body, (std::vector<std::uint8_t>{1, 2, 3}));
  bridge.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  EXPECT_EQ(seen.url, "http://192.168.1.5:8080/14.0.1/time");
}

TEST(ServerBridge, EaHostsStayClosed) {
  auto offline = offlineServer();
  int calls = 0;
  ServerBridge bridge({"http://127.0.0.1:8080", "14.0.1", "abc", ""},
                      [&calls](const HttpRequest&, std::string&) {
                        ++calls;
                        return std::optional<HttpReply>(HttpReply{200, {}, {}});
                      },
                      offline, [](const std::string&) {});
  EXPECT_FALSE(bridge.handle("POST", "https://0037-assets.cloudcell.com:443//assetman/assetManDownloadPackHash.php", {}));
  EXPECT_FALSE(bridge.handle("GET", "https://firemonkeys.akamaized.net/rr3/live/x.bin", {}));
  EXPECT_EQ(calls, 0);
}

TEST(ServerBridge, UnreachableServerPlaysOffline) {
  auto offline = offlineServer();
  int calls = 0;
  std::string logged;
  ServerBridge bridge({"http://127.0.0.1:9", "14.0.1", "abc", ""},
                      [&calls](const HttpRequest&, std::string& why) {
                        ++calls;
                        why = "connection refused";
                        return std::optional<HttpReply>();
                      },
                      offline, [&logged](const std::string& text) { logged = text; });
  auto reply = bridge.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  ASSERT_TRUE(reply) << "the offline server answers";
  EXPECT_EQ(reply->status, 200);
  EXPECT_FALSE(bridge.online());
  EXPECT_NE(logged.find("connection refused"), std::string::npos);
  bridge.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  EXPECT_EQ(calls, 1) << "no new try once offline";
}

TEST(ServerBridge, RefusedTokenPlaysOffline) {
  auto offline = offlineServer();
  ServerBridge bridge({"http://127.0.0.1:8080", "14.0.1", "old", ""},
                      [](const HttpRequest&, std::string&) { return std::optional<HttpReply>(HttpReply{401, {}, {}}); },
                      offline, [](const std::string&) {});
  auto reply = bridge.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  ASSERT_TRUE(reply);
  EXPECT_EQ(reply->status, 200);
  EXPECT_FALSE(bridge.online());
}

TEST(ServerBridge, PathOfGameUrls) {
  EXPECT_EQ(pathOf("https://a.cloudcell.com:443//assetman/x.php"), "/assetman/x.php");
  EXPECT_EQ(pathOf("https://a.cloudcell.com:443/CC_Sync.php?x=1"), "/CC_Sync.php");
  EXPECT_EQ(rr3::bridge::hostOf("http://192.168.1.5:8080"), "192.168.1.5");
}

}  // namespace

namespace {

TEST(ServerBridge, ExpiredTokenRenewedOnceThenSentAgain) {
  auto offline = rr3::offline::OfflineServer(std::filesystem::temp_directory_path() / "rr3-bridge-renew.json",
                                             [] { return 0.0; });
  std::vector<std::string> sent;
  auto http = [&sent](const rr3::platform::HttpRequest& r, std::string&) -> std::optional<rr3::platform::HttpReply> {
    if (r.url.ends_with("/.well-known/openid-configuration")) {
      std::string body = R"({"token_endpoint":"http://s/auth/realms/rr3/protocol/openid-connect/token"})";
      return rr3::platform::HttpReply{200, {}, std::vector<std::uint8_t>(body.begin(), body.end())};
    }
    if (r.url.ends_with("/openid-connect/token")) {
      std::string body = R"({"access_token":"new","refresh_token":"r2"})";
      return rr3::platform::HttpReply{200, {}, std::vector<std::uint8_t>(body.begin(), body.end())};
    }
    for (const auto& [k, v] : r.headers) {
      if (k == "Authorization") sent.push_back(v);
    }
    return rr3::platform::HttpReply{sent.back() == "Bearer new" ? 200 : 401, {}, {}};
  };
  // a refresh token issued by http://s/auth/realms/rr3: {"iss":"http://s/auth/realms/rr3"}
  auto tokens = std::make_shared<rr3::bridge::TokenSource>(
      "http://s", "old", "e30.eyJpc3MiOiJodHRwOi8vcy9hdXRoL3JlYWxtcy9ycjMifQ.x", http);
  rr3::bridge::ServerBridge bridge({"http://s", "14.0.1", "old", "r1"}, http, offline, [](const std::string&) {}, tokens);
  auto reply = bridge.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  ASSERT_TRUE(reply);
  EXPECT_EQ(sent, (std::vector<std::string>{"Bearer old", "Bearer new"}));
  EXPECT_TRUE(bridge.online());
  EXPECT_EQ(tokens->access(), "new");
}

TEST(TokenSource, RenewedRefreshTokenKeptAndIssuerChecked) {
  std::vector<std::string> urls;
  auto http = [&urls](const rr3::platform::HttpRequest& r, std::string&) -> std::optional<rr3::platform::HttpReply> {
    urls.push_back(r.url);
    std::string body = r.url.ends_with("/openid-configuration")
                           ? R"({"token_endpoint":"http://s/auth/realms/rr3/protocol/openid-connect/token"})"
                           : R"({"access_token":"new","refresh_token":"r2"})";
    return rr3::platform::HttpReply{200, {}, std::vector<std::uint8_t>(body.begin(), body.end())};
  };
  std::vector<std::string> kept;
  // {"iss":"http://s/auth/realms/rr3"}
  rr3::bridge::TokenSource tokens("http://s", "", "e30.eyJpc3MiOiJodHRwOi8vcy9hdXRoL3JlYWxtcy9ycjMifQ.x", http,
                                  [&kept](const std::string& refresh) { kept.push_back(refresh); });
  ASSERT_TRUE(tokens.renew());
  EXPECT_EQ(tokens.access(), "new");
  EXPECT_EQ(kept, (std::vector<std::string>{"r2"}));
  EXPECT_EQ(urls, (std::vector<std::string>{"http://s/auth/realms/rr3/.well-known/openid-configuration",
                                            "http://s/auth/realms/rr3/protocol/openid-connect/token"}));
  // a token of another server's issuer ({"iss":"http://evil/realms/x"}) is never sent anywhere
  urls.clear();
  rr3::bridge::TokenSource foreign("http://s", "", "e30.eyJpc3MiOiJodHRwOi8vZXZpbC9yZWFsbXMveCJ9.x", http);
  EXPECT_FALSE(foreign.renew());
  EXPECT_TRUE(urls.empty());
}

}  // namespace
