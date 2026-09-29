// Task 3: the Java classes the SDKs inside the game use: collections, the UI queue, Nimble's
// offline startup and Glu's platform answers.
#include <gtest/gtest.h>

#include "engine/jni/Java.h"
#include "engine/jni/classes/Classes.h"
#include "gamefiles/TestApk.h"

namespace rr3::engine::jni {
namespace {

class Classes : public ::testing::Test {
 protected:
  Classes() {
    installLanguage(vm);
    installCollections(vm);
    services.deviceUid = "0123456789abcdef";
    services.appVersion = "14.0.1";
    services.sharedPreferences = folder.path() / "shared_prefs";
    services.rewardedVideos = true;
    installGlu(vm, services);
    installNimble(vm, services);
    vm.natives([this](const std::string& c, const std::string& n, Handle self,
                      std::vector<std::uint64_t> ints) {
      calls.push_back(c.substr(c.rfind('/') + 1) + "." + n);
      lastSelf = self;
      lastIntegers = std::move(ints);
      return std::string();
    });
  }
  Value call(Handle self, const std::string& cls, const std::string& name,
             std::vector<Value> args = {}) {
    const auto* m = vm.find(cls, name, "");
    EXPECT_NE(m, nullptr) << cls << "." << name;
    return m == nullptr ? Value{} : (*m)(vm, self, args);
  }
  Value s(const std::string& text) { return Value::handle(vm.string(text)); }

  test::TempFolder folder;
  Services services;
  Vm vm{[](const std::string&) {}};
  std::vector<std::string> calls;
  Handle lastSelf = 0;
  std::vector<std::uint64_t> lastIntegers;
};

TEST_F(Classes, MapKeysAreEqualByText) {
  auto map = vm.make({"java/util/HashMap", {}, {}});
  call(map, "java/util/HashMap", "<init>");
  call(map, "java/util/HashMap", "put", {s("a"), s("1")});
  call(map, "java/util/HashMap", "put", {s("a"), s("2")});
  EXPECT_EQ(call(map, "java/util/HashMap", "size").asInt(), 1);
  EXPECT_EQ(vm.text(call(map, "java/util/HashMap", "get", {s("a")}).bits), "2");
  EXPECT_EQ(call(map, "java/util/HashMap", "containsKey", {s("b")}).asInt(), 0);
  auto entries = call(map, "java/util/HashMap", "entrySet").bits;
  auto it = call(entries, "java/util/HashSet", "iterator").bits;
  ASSERT_EQ(call(it, "java/util/Iterator", "hasNext").asInt(), 1);
  auto entry = call(it, "java/util/Iterator", "next").bits;
  EXPECT_EQ(vm.text(call(entry, "java/util/Map$Entry", "getKey").bits), "a");
  EXPECT_EQ(call(it, "java/util/Iterator", "hasNext").asInt(), 0);
}

TEST_F(Classes, BoxesKeepTheirValue) {
  auto seven = call(0, "java/lang/Integer", "valueOf", {Value::of(7)}).bits;
  EXPECT_EQ(call(seven, "java/lang/Integer", "intValue").asInt(), 7);
  EXPECT_TRUE(vm.isInstance(seven, "java/lang/Number"));
}

TEST_F(Classes, QueueRunsInOrderWithinItsBudget) {
  std::vector<int> ran;
  vm.post([&] { ran.push_back(1); });
  vm.post([&] {
    ran.push_back(2);
    vm.post([&] { ran.push_back(3); });
  });
  EXPECT_EQ(vm.runQueue(std::chrono::seconds(1)), 3U)
      << "work queued while running runs too when time is left";
  EXPECT_EQ(ran, (std::vector<int>{1, 2, 3}));
  EXPECT_EQ(vm.queued(), 0U);
}

TEST_F(Classes, NimbleStartsOfflineInTheOrderOfItsSdk) {
  call(0, "com/ea/nimble/bridge/NimbleCppComponentRegistrar", "register", {s("first")});
  auto receiver = vm.make({"com/ea/nimble/bridge/BaseNativeCallback", {}, {}});
  call(receiver, "com/ea/nimble/bridge/BaseNativeCallback", "<init>", {Value::of(42)});
  call(0, "com/ea/nimble/Utility", "registerReceiver",
       {s("nimble.environment.notification.startup_requests_finished"), Value::handle(receiver)});
  call(0, "com/ea/nimble/Base", "setupNimble");
  EXPECT_TRUE(calls.empty()) << "nothing before the UI queue runs";
  vm.runQueue(std::chrono::seconds(1));
  EXPECT_EQ(calls, (std::vector<std::string>{
                       "NimbleCppComponentRegistrar$NimbleCppComponent.setup",
                       "NimbleCppComponentRegistrar$NimbleCppComponent.restore",
                       "NimbleCppApplicationLifeCycle.onApplicationLaunch",
                       "NimbleCppComponentRegistrar$NimbleCppComponent.resume",
                       "NimbleCppApplicationLifeCycle.onApplicationResume",
                       "BaseNativeCallback.nativeCallback",
                   }));
  ASSERT_EQ(lastIntegers.size(), 2U);
  EXPECT_EQ(lastIntegers[0], 42U);
  auto* arguments = vm.object(lastIntegers[1]);
  ASSERT_NE(arguments, nullptr);
  const auto& items = std::get<std::vector<Handle>>(arguments->data);
  EXPECT_EQ(vm.text(items[0]), "nimble.environment.notification.startup_requests_finished");
  EXPECT_EQ(vm.text(call(items[1], "java/util/HashMap", "get", {s("result")}).bits), "0")
      << "offline";

  calls.clear();
  call(0, "com/ea/nimble/bridge/NimbleCppComponentRegistrar", "register", {s("late")});
  vm.runQueue(std::chrono::seconds(1));
  EXPECT_EQ(calls.size(), 3U)
      << "a component registered after setup is set up, restored and resumed";
}

TEST_F(Classes, GluPlatformAndPreferences) {
  vm.screen(1920, 1080);
  const char* platform = "csdk/glucentralservices/util/AndroidPlatform";
  EXPECT_EQ(vm.text(call(0, platform, "getScreenSize").bits), "1920x1080");
  EXPECT_EQ(vm.text(call(0, platform, "generateUUID").bits)->size(), 32U);
  auto pairs =
      vm.make({"[Ljava/lang/String;", std::vector<Handle>{vm.string("k"), vm.string("v")}, {}});
  call(0, platform, "writeProperties", {s("glu"), Value::handle(pairs)});
  auto keys = vm.make(
      {"[Ljava/lang/String;", std::vector<Handle>{vm.string("k"), vm.string("missing")}, {}});
  auto read = call(0, platform, "readProperties", {s("glu"), Value::handle(keys)}).bits;
  const auto& out = std::get<std::vector<Handle>>(vm.object(read)->data);
  ASSERT_EQ(out.size(), 2U);
  EXPECT_EQ(vm.text(out[1]), "v");
  EXPECT_TRUE(std::filesystem::exists(folder.path() / "shared_prefs" / "glu.json"));
}

TEST_F(Classes, RewardedVideoIsGrantedAtOnce) {
  auto bridge = vm.make({"csdk/gluads/GluAdsNativeBridge", {}, {}});
  call(bridge, "csdk/gluads/GluAdsNativeBridge", "<init>", {Value::of(0x1234), s("1")});
  auto ads =
      call(bridge, "csdk/gluads/GluAdsNativeBridge", "createGluAds", {s("{}"), Value{}}).bits;
  call(ads, "csdk/gluads/IAdvertising", "show", {s("rewarded"), s("Crew_Hire"), Value{}});
  vm.runQueue(std::chrono::seconds(1));
  EXPECT_EQ(calls, (std::vector<std::string>{"GluAdsNativeBridge.onPlacementEvent",
                                             "GluAdsNativeBridge.onRewardReceived",
                                             "GluAdsNativeBridge.onPlacementEvent"}));
  EXPECT_EQ(lastIntegers[0], 0x1234U) << "the bridge's native pointer comes first";
}

TEST(Ads, OffNoVideoIsEverAvailable) {
  Vm vm{[](const std::string&) {}};
  installCollections(vm);
  installGlu(vm, {});
  std::vector<std::string> events;
  vm.natives([&](const std::string&, const std::string&, Handle, std::vector<std::uint64_t> ints) {
    events.push_back(vm.text(ints[3]).value_or(""));
    return std::string();
  });
  auto bridge = vm.make({"csdk/gluads/GluAdsNativeBridge", {}, {}});
  auto ads = (*vm.find("csdk/gluads/GluAdsNativeBridge", "createGluAds", ""))(vm, bridge, {}).bits;
  std::vector<Value> args{Value::handle(vm.string("rewarded")),
                          Value::handle(vm.string("Crew_Hire")), Value{}};
  EXPECT_EQ((*vm.find("csdk/gluads/IAdvertising", "isLoaded", ""))(vm, ads, args).asInt(), 0);
  (*vm.find("csdk/gluads/IAdvertising", "show", ""))(vm, ads, args);
  vm.runQueue(std::chrono::seconds(1));
  EXPECT_EQ(events, (std::vector<std::string>{"showFailed"}));
}

}  // namespace
}  // namespace rr3::engine::jni
