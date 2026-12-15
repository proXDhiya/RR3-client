// The launcher's accounts: the browser sign-in with PKCE, the device code fallback, refresh, sign-out,
// the server's versions, and profiles on disk.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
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

// a token with this payload, as Keycloak's are read (header and signature are not)
std::string token(const nlohmann::json& payload) {
  static const char* const kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string text = payload.dump();
  std::string out;
  unsigned bits = 0;
  int count = 0;
  for (unsigned char c : text) {
    bits = (bits << 8U) | c;
    count += 8;
    while (count >= 6) {
      count -= 6;
      out.push_back(kAlphabet[(bits >> static_cast<unsigned>(count)) & 63U]);
    }
  }
  if (count > 0) out.push_back(kAlphabet[(bits << static_cast<unsigned>(6 - count)) & 63U]);
  return "e30." + out + ".sig";
}

std::string bodyOf(const HttpRequest& r) { return {r.body.begin(), r.body.end()}; }

const Endpoints kEndpoints{"http://s/auth/realms/rr3/protocol/openid-connect/auth",
                           "http://s/auth/realms/rr3/protocol/openid-connect/token",
                           "http://s/auth/realms/rr3/protocol/openid-connect/revoke",
                           "http://s/auth/realms/rr3/protocol/openid-connect/auth/device"};

// the browser coming back to the listener: each request in turn, and the pages answered
class FakeListener final : public rr3::platform::Loopback {
 public:
  explicit FakeListener(std::vector<std::string> requests) : requests_(std::move(requests)) {}
  int port() const override { return 51234; }
  std::optional<std::string> next(std::chrono::milliseconds) override {
    if (requests_.empty()) return std::nullopt;
    auto target = requests_.front();
    requests_.erase(requests_.begin());
    return target;
  }
  void answer(int status, const std::string&) override { answers.push_back(status); }
  void cancel() override {}
  std::vector<int> answers;

 private:
  std::vector<std::string> requests_;
};

TEST(Pkce, ChallengeOfTheRfc7636Example) {
  EXPECT_EQ(pkceOf("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk").challenge, "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
  auto made = newPkce();
  EXPECT_GE(made.verifier.size(), 43U);
  EXPECT_LE(made.verifier.size(), 128U);
  EXPECT_EQ(made.verifier.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~"), std::string::npos);
  EXPECT_NE(made.verifier, newPkce().verifier);
  EXPECT_EQ(made.challenge, pkceOf(made.verifier).challenge);
}

TEST(Accounts, EndpointsFromTheServersDiscovery) {
  Accounts accounts([](const HttpRequest& r, std::string&) {
    EXPECT_EQ(r.url, "http://s/auth/realms/rr3/.well-known/openid-configuration");
    return std::optional(json(200, {{"authorization_endpoint", kEndpoints.authorization}, {"token_endpoint", kEndpoints.token},
                                    {"revocation_endpoint", "http://elsewhere/revoke"},
                                    {"device_authorization_endpoint", kEndpoints.device}}));
  });
  auto found = accounts.endpoints("http://s");
  ASSERT_TRUE(std::holds_alternative<Endpoints>(found));
  EXPECT_EQ(std::get<Endpoints>(found).token, kEndpoints.token);
  EXPECT_EQ(std::get<Endpoints>(found).revocation, "");  // never another host
}

TEST(Accounts, SignInPageAddress) {
  AuthorizeRequest request{"http://127.0.0.1:51234/callback", "chal", "st", "no", false, false};
  EXPECT_EQ(authorizeUrl(kEndpoints, request),
            "http://s/auth/realms/rr3/protocol/openid-connect/auth?response_type=code&client_id=rr3-client"
            "&redirect_uri=http%3A%2F%2F127.0.0.1%3A51234%2Fcallback&scope=openid&state=st&nonce=no"
            "&code_challenge=chal&code_challenge_method=S256&prompt=login");
  request.keepSignedIn = true;
  request.createAccount = true;
  auto url = authorizeUrl(kEndpoints, request);
  EXPECT_NE(url.find("&scope=openid%20offline_access&"), std::string::npos);
  EXPECT_TRUE(url.ends_with("&prompt=create"));
  auto signIn = Accounts::browserSignIn(kEndpoints, 51234, false, false);
  EXPECT_EQ(signIn.request.redirect, "http://127.0.0.1:51234/callback");
  EXPECT_EQ(signIn.request.challenge, pkceOf(signIn.pkce.verifier).challenge);
  EXPECT_NE(signIn.request.state, signIn.request.nonce);
  EXPECT_EQ(signIn.url, authorizeUrl(kEndpoints, signIn.request));
}

TEST(Accounts, AnswerCheckedAgainstTheState) {
  auto code = codeFromRedirect("/callback?state=abc&session_state=x&code=c%2B1", "abc");
  ASSERT_TRUE(std::holds_alternative<std::string>(code));
  EXPECT_EQ(std::get<std::string>(code), "c+1");
  EXPECT_TRUE(std::holds_alternative<Failed>(codeFromRedirect("/callback?state=other&code=c", "abc")));
  EXPECT_TRUE(std::holds_alternative<Failed>(codeFromRedirect("/callback?code=c", "")));
  auto refused = codeFromRedirect("/callback?error=access_denied&state=abc", "abc");
  ASSERT_TRUE(std::holds_alternative<Failed>(refused));
  EXPECT_EQ(std::get<Failed>(refused).why, "the sign-in was refused");
}

TEST(Accounts, BrowserSignIn) {
  auto signIn = Accounts::browserSignIn(kEndpoints, 51234, false, false);
  std::vector<HttpRequest> seen;
  Accounts accounts([&](const HttpRequest& r, std::string&) {
    seen.push_back(r);
    return std::optional(json(200, {{"access_token", "a"}, {"refresh_token", "r"},
                                    {"id_token", token({{"nonce", signIn.request.nonce}, {"preferred_username", "driver1"}})}}));
  });
  FakeListener browser({"/favicon.ico", "/callback?code=the-code&state=" + signIn.request.state});
  auto done = accounts.finishBrowserSignIn(signIn, browser, std::chrono::minutes(5));
  ASSERT_TRUE(std::holds_alternative<Tokens>(done));
  EXPECT_EQ(std::get<Tokens>(done).user, "driver1");
  EXPECT_EQ(std::get<Tokens>(done).refresh, "r");
  EXPECT_EQ(browser.answers, (std::vector<int>{404, 200}));
  ASSERT_EQ(seen.size(), 1U);
  EXPECT_EQ(seen[0].url, kEndpoints.token);
  EXPECT_EQ(bodyOf(seen[0]), "grant_type=authorization_code&client_id=rr3-client&code=the-code"
                             "&redirect_uri=http%3A%2F%2F127.0.0.1%3A51234%2Fcallback&code_verifier=" + signIn.pkce.verifier);
}

TEST(Accounts, BrowserSignInRefusesAnotherAnswer) {
  auto signIn = Accounts::browserSignIn(kEndpoints, 51234, false, false);
  int calls = 0;
  Accounts accounts([&](const HttpRequest&, std::string&) {
    ++calls;
    return std::optional(json(200, {{"access_token", "a"}, {"id_token", token({{"nonce", "not-ours"}})}}));
  });
  FakeListener forged({"/callback?code=c&state=forged"});
  EXPECT_TRUE(std::holds_alternative<Failed>(accounts.finishBrowserSignIn(signIn, forged, std::chrono::minutes(5))));
  EXPECT_EQ(forged.answers, (std::vector<int>{400}));
  EXPECT_EQ(calls, 0);
  FakeListener replayed({"/callback?code=c&state=" + signIn.request.state});
  EXPECT_TRUE(std::holds_alternative<Failed>(accounts.finishBrowserSignIn(signIn, replayed, std::chrono::minutes(5))));
  FakeListener silent({});
  auto late = accounts.finishBrowserSignIn(signIn, silent, std::chrono::minutes(5));
  ASSERT_TRUE(std::holds_alternative<Failed>(late));
  EXPECT_NE(std::get<Failed>(late).why.find("too long"), std::string::npos);
}

TEST(Accounts, NoBrowser) {
  int polls = 0;
  std::vector<HttpRequest> seen;
  auto pkce = pkceOf("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk");
  Accounts accounts([&](const HttpRequest& r, std::string&) -> std::optional<HttpReply> {
    seen.push_back(r);
    if (r.url == kEndpoints.device) {
      return json(200, {{"device_code", "dev"}, {"user_code", "ABCD-EFGH"},
                        {"verification_uri_complete", "http://s/auth/realms/rr3/device?user_code=ABCD-EFGH"},
                        {"interval", 5}, {"expires_in", 600}});
    }
    if (++polls < 2) return json(400, {{"error", "authorization_pending"}});
    return json(200, {{"access_token", "a"}, {"refresh_token", "r"}, {"id_token", token({{"preferred_username", "driver1"}})}});
  });
  auto start = accounts.startSignIn(kEndpoints, pkce, false);
  ASSERT_TRUE(std::holds_alternative<DeviceCode>(start));
  EXPECT_EQ(std::get<DeviceCode>(start).userCode, "ABCD-EFGH");
  EXPECT_EQ(bodyOf(seen[0]), "client_id=rr3-client&scope=openid&code_challenge=E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"
                             "&code_challenge_method=S256");
  EXPECT_TRUE(std::holds_alternative<Pending>(accounts.poll(kEndpoints, "dev", pkce)));
  auto done = accounts.poll(kEndpoints, "dev", pkce);
  ASSERT_TRUE(std::holds_alternative<Tokens>(done));
  EXPECT_EQ(std::get<Tokens>(done).user, "driver1");
  auto body = bodyOf(seen.back());
  EXPECT_NE(body.find("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code"), std::string::npos);
  EXPECT_NE(body.find("&code_verifier=dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), std::string::npos);
}

TEST(Accounts, KeepMeSignedIn) {
  std::vector<HttpRequest> seen;
  Accounts accounts([&](const HttpRequest& r, std::string&) {
    seen.push_back(r);
    return std::optional(json(200, {{"access_token", token({{"preferred_username", "driver1"}})}, {"refresh_token", "r2"}}));
  });
  EXPECT_NE(Accounts::browserSignIn(kEndpoints, 1, true, false).url.find("offline_access"), std::string::npos);
  (void)accounts.startSignIn(kEndpoints, newPkce(), true);
  EXPECT_NE(bodyOf(seen[0]).find("scope=openid%20offline_access"), std::string::npos);
  auto renewed = accounts.refresh(kEndpoints, "r1");
  ASSERT_TRUE(std::holds_alternative<Tokens>(renewed));
  EXPECT_EQ(std::get<Tokens>(renewed).refresh, "r2");
  EXPECT_EQ(bodyOf(seen.back()), "grant_type=refresh_token&client_id=rr3-client&refresh_token=r1");
}

TEST(Accounts, SignOut) {
  std::vector<HttpRequest> seen;
  bool revoked = false;
  Accounts accounts([&](const HttpRequest& r, std::string&) {
    seen.push_back(r);
    if (r.url == kEndpoints.revocation) {
      revoked = true;
      return std::optional(json(200, nlohmann::json::object()));
    }
    // the server refuses the old token once it is revoked
    return std::optional(revoked ? json(400, {{"error", "invalid_grant"}}) : json(200, {{"access_token", "a"}}));
  });
  EXPECT_TRUE(accounts.revoke(kEndpoints, "r1"));
  EXPECT_EQ(bodyOf(seen[0]), "client_id=rr3-client&token=r1&token_type_hint=refresh_token");
  EXPECT_TRUE(std::holds_alternative<Failed>(accounts.refresh(kEndpoints, "r1")));
  EXPECT_FALSE(accounts.revoke(Endpoints{}, "r1"));
}

TEST(Accounts, RefusedAndUnreachable) {
  Accounts refused([](const HttpRequest&, std::string&) { return std::optional(json(400, {{"error", "access_denied"}})); });
  EXPECT_TRUE(std::holds_alternative<Failed>(refused.poll(kEndpoints, "dev", newPkce())));
  Accounts down([](const HttpRequest&, std::string& why) {
    why = "connection refused";
    return std::optional<HttpReply>();
  });
  auto found = down.endpoints("http://s");
  ASSERT_TRUE(std::holds_alternative<Failed>(found));
  EXPECT_NE(std::get<Failed>(found).why.find("connection refused"), std::string::npos);
  std::string why;
  EXPECT_FALSE(down.serverInfo("http://s", why));
}

TEST(Accounts, Connect) {
  Accounts accounts([](const HttpRequest& r, std::string&) {
    EXPECT_EQ(r.url, "http://s:8080/versions");
    return std::optional(json(200, {{"supported", {"14.0.1", "13.5.0"}}}));
  });
  std::string why;
  auto info = accounts.serverInfo("http://s:8080", why);
  ASSERT_TRUE(info);
  EXPECT_EQ(info->name, "s:8080");
  EXPECT_TRUE(info->supports("14.0.1"));
  EXPECT_FALSE(info->supports("12.0.0"));
  Accounts named([](const HttpRequest&, std::string&) {
    return std::optional(json(200, {{"name", "Home server"}, {"supported", {"14.0.1"}}}));
  });
  EXPECT_EQ(named.serverInfo("https://rr3.example.org", why)->name, "Home server");
  Accounts other([](const HttpRequest&, std::string&) { return std::optional(json(404, {{"error", "Not Found"}})); });
  EXPECT_FALSE(other.serverInfo("http://s", why));
  EXPECT_NE(why.find("not an RR3 server"), std::string::npos);
}

// the keyring of a test: in memory
class FakeKeyring final : public rr3::platform::Secrets {
 public:
  bool store(const rr3::platform::SecretKey& key, const std::string& secret) override {
    items[key.career + " " + key.server] = secret;
    return true;
  }
  std::optional<std::string> find(const rr3::platform::SecretKey& key) const override {
    auto it = items.find(key.career + " " + key.server);
    if (it == items.end()) return std::nullopt;
    return it->second;
  }
  void erase(const rr3::platform::SecretKey& key) override { items.erase(key.career + " " + key.server); }
  bool inKeyring() const override { return true; }
  std::map<std::string, std::string> items;
};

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
  auto keyring = std::make_shared<FakeKeyring>();
  ProfileStore store(root / "profiles", root / "launcher.json", keyring);
  std::string why;
  ASSERT_TRUE(store.create("home", why)) << why;
  EXPECT_FALSE(store.create("home", why));
  ASSERT_TRUE(store.create("offline", why));
  EXPECT_EQ(store.list()[0].server, "");  // a new career plays offline
  EXPECT_FALSE(store.connect("home", "ftp://x", why));
  ASSERT_TRUE(store.connect("home", "http://192.168.1.5:8080/", why)) << why;
  store.signIn("home", "dhiya", {"access", "refresh", "dhiya"});
  auto list = store.list();
  ASSERT_EQ(list.size(), 2U);
  EXPECT_TRUE(list[0].signedIn);
  EXPECT_EQ(list[0].server, "http://192.168.1.5:8080");
  EXPECT_EQ(store.refreshToken("home"), "refresh");
  EXPECT_EQ(keyring->items.at("home http://192.168.1.5:8080"), "refresh");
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

TEST(Profiles, Disconnect) {
  auto root = std::filesystem::temp_directory_path() / "rr3-profile-disconnect";
  std::filesystem::remove_all(root);
  auto keyring = std::make_shared<FakeKeyring>();
  ProfileStore store(root / "profiles", root / "launcher.json", keyring);
  std::string why;
  ASSERT_TRUE(store.create("home", why));
  ASSERT_TRUE(store.connect("home", "http://s", why));
  store.signIn("home", "driver1", {"access", "refresh", "driver1"});
  std::ofstream(root / "profiles" / "home" / "progress.db") << "the career's save";
  store.disconnect("home");
  auto home = store.list().at(0);
  EXPECT_EQ(home.server, "");
  EXPECT_FALSE(home.signedIn);
  EXPECT_FALSE(store.refreshToken("home"));
  EXPECT_TRUE(std::filesystem::exists(root / "profiles" / "home" / "progress.db"));
  EXPECT_TRUE(keyring->items.empty());
}

nlohmann::json readFile(const std::filesystem::path& file) {
  std::ifstream in(file);
  return nlohmann::json::parse(in);
}

TEST(Profiles, Stored) {
  auto root = std::filesystem::temp_directory_path() / "rr3-profile-keyring";
  std::filesystem::remove_all(root);
  auto keyring = std::make_shared<FakeKeyring>();
  ProfileStore store(root / "profiles", root / "launcher.json", keyring);
  std::string why;
  ASSERT_TRUE(store.create("home", why));
  ASSERT_TRUE(store.connect("home", "http://s", why));
  store.signIn("home", "driver1", {"access", "refresh", "driver1"});
  EXPECT_EQ(readFile(root / "profiles" / "home" / "server.json"),
            (nlohmann::json{{"url", "http://s"}, {"user", "driver1"}}));
  store.keepRefreshToken("home", "rotated");
  EXPECT_EQ(store.refreshToken("home"), "rotated");
  EXPECT_TRUE(store.tokensInKeyring());
}

TEST(Profiles, TokensOfAnOlderLauncherMovedToTheKeyring) {
  auto root = std::filesystem::temp_directory_path() / "rr3-profile-move";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root / "profiles" / "old");
  std::ofstream(root / "profiles" / "old" / "server.json")
      << R"({"url":"http://s","user":"driver1","token":"a","refresh":"r"})";
  auto keyring = std::make_shared<FakeKeyring>();
  ProfileStore store(root / "profiles", root / "launcher.json", keyring);
  EXPECT_EQ(store.moveTokensToKeyring(), 1);
  EXPECT_EQ(readFile(root / "profiles" / "old" / "server.json"),
            (nlohmann::json{{"url", "http://s"}, {"user", "driver1"}}));
  EXPECT_EQ(store.refreshToken("old"), "r");
  EXPECT_TRUE(store.list().at(0).signedIn);
  EXPECT_EQ(store.moveTokensToKeyring(), 0);
}

}  // namespace
