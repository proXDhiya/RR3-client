// Glu's SDKs as the game sees them. Central services (AndroidPlatform) describe the PC and keep the
// game's small stores. Ads: with rewarded videos on, a video is always there and "watching" it is
// instant (loadFinished, showStarted, the reward, showFinished, the order a finished video gives);
// off, no video is ever available. Analytics and customer support are not created, as on a phone
// where they are switched off: the game checks for null.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <random>
#include <sstream>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

constexpr const char* kPlatform = "csdk/glucentralservices/util/AndroidPlatform";
constexpr const char* kBridge = "csdk/gluads/GluAdsNativeBridge";
constexpr const char* kAds = "csdk/gluads/IAdvertising";
constexpr std::int64_t kCpuCores = 8;
constexpr std::int64_t kDeviceTier = 3;
constexpr double kRamGiB = 8.0;

Method text(std::string value) {
  return [value = std::move(value)](Vm& vm, Handle, std::span<const Value>) {
    return Value::handle(vm.string(value));
  };
}

Method answer(Value value) {
  return [value](Vm&, Handle, std::span<const Value>) { return value; };
}

std::string textOf(Vm& vm, Value value) { return vm.text(value.bits).value_or(""); }

// the game's shared preferences files, one JSON object per name
class Preferences {
 public:
  explicit Preferences(std::filesystem::path folder) : folder_(std::move(folder)) {}
  nlohmann::json load(const std::string& name) const {
    std::ifstream in(file(name));
    if (!in) return nlohmann::json::object();
    auto data = nlohmann::json::parse(in, nullptr, false);
    return data.is_object() ? data : nlohmann::json::object();
  }
  void save(const std::string& name, const nlohmann::json& data) const {
    std::error_code ignored;
    std::filesystem::create_directories(folder_, ignored);
    std::ofstream(file(name)) << data.dump();
  }

 private:
  std::filesystem::path file(const std::string& name) const {
    return folder_ / (std::filesystem::path(name).filename().string() + ".json");
  }
  std::filesystem::path folder_;
};

void installPlatform(Vm& vm, const Services& services) {
  auto store = std::make_shared<std::pair<std::mutex, std::map<std::string, Handle>>>();
  auto prefs = std::make_shared<Preferences>(services.sharedPreferences);
  vm.method(kPlatform, "<init>", "", answer({}));
  vm.method(kPlatform, "generateUUID", "", [](Vm& vm, Handle, std::span<const Value>) {
    static std::mutex lock;
    static std::random_device seed;
    static std::mt19937_64 random(seed());
    std::lock_guard guard(lock);
    std::ostringstream hex;
    hex << std::hex;
    for (int i = 0; i < 2; ++i) hex << std::setw(16) << std::setfill('0') << random();
    return Value::handle(vm.string(hex.str()));
  });
  vm.method(kPlatform, "getApplicationID", "", text("com.ea.games.r3_row"));
  vm.method(kPlatform, "getApplicationVersion", "", text(services.appVersion));
  vm.method(kPlatform, "getCpuCoreCount", "", answer(Value::of(kCpuCores)));
  vm.method(kPlatform, "getCpuName", "", text("ARMv8"));
  vm.method(kPlatform, "getDeviceTier", "", answer(Value::of(kDeviceTier)));
  vm.method(kPlatform, "getETC2IfSupported", "", text(""));
  vm.method(kPlatform, "getGpuDeviceName", "", text("Desktop GPU"));
  vm.method(kPlatform, "getGpuDeviceVendor", "", text("Mesa"));
  vm.method(kPlatform, "getRamAmount", "", answer(Value::ofDouble(kRamGiB)));
  vm.method(kPlatform, "getLanguage", "", text("en"));
  vm.method(kPlatform, "getScreenSize", "", [](Vm& vm, Handle, std::span<const Value>) {
    auto [width, height] = vm.screen();
    return Value::handle(vm.string(std::to_string(width) + "x" + std::to_string(height)));
  });
  vm.method(kPlatform, "privateFilePath", "", text("/data/data/com.ea.games.r3_row/files"));
  vm.method(kPlatform, "checkPrivateDirectoryExists", "", answer(Value::of(1)));
  for (const char* name : {"registerApplicationEvent", "destroy"}) {
    vm.method(kPlatform, name, "", answer({}));
  }
  // timers (the consent timeout among them): onTimerEvent(pointer) once the delay has passed
  vm.method(kPlatform, "scheduleEvent", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto delay = std::chrono::milliseconds(std::max<std::int64_t>(a[0].asLong(), 0));
    auto pointer = a[1].bits;
    vm.postAfter(delay, [&vm, self, pointer] { vm.callNative(kPlatform, "onTimerEvent", self, {pointer}); });
    return Value{};
  });
  vm.method(kPlatform, "readAssetAsString", "", [services](Vm& vm, Handle, std::span<const Value> a) {
    auto name = vm.text(a[0].bits);
    auto content = name && services.apkAsset ? services.apkAsset(*name) : std::nullopt;
    return Value::handle(content ? vm.string(*content) : 0);
  });
  // the consent form (a WebView on a phone) answered as a player who gave the birth month and accepted
  // the terms: non personalised ads, no tracking; without an answer the game takes the player for a
  // child, which hides online multiplayer
  vm.method(kPlatform, "showConsent", "", [services](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[0].bits;
    auto events = a[1].bits;
    auto conf = nlohmann::json::parse(vm.text(a[3].bits).value_or("{}"), nullptr, false);
    if (!conf.is_object()) conf = nlohmann::json::object();
    nlohmann::json result = {{"terms", "yes"}, {"privacy", "showATT"}};
    std::vector<std::string> said;
    if (conf.value("show_age_gate", true)) {
      result["date_of_birth"] = services.birthMonth;
      said = {"AGE_GATE_SHOWN", "NOTICE_ACCEPTED"};
    } else if (conf.value("show_terms_update", false)) {
      said = {"NOTICE_SHOWN", "NOTICE_ACCEPTED"};
    }
    if (conf.value("show_ads_consent", false)) {
      result["ads"] = "non_personalized";
      said.insert(said.end(), {"ADS_CONSENT_SHOWN", "ADS_CONSENT_DECLINED"});
    }
    if (conf.value("show_ea_targeted_marketing", false)) result["marketing"] = "no";
    vm.postAfter(std::chrono::milliseconds(50), [&vm, self, pointer, events, said, text = result.dump()] {
      for (const auto& event : said) vm.callNative(kPlatform, "onConsentEvent", self, {events, vm.string(event)});
      vm.callNative(kPlatform, "onShowConsentComplete", self, {pointer, vm.string(text)});
      vm.callNative(kPlatform, "deleteConsentCallbacks", self, {pointer, events});
    });
    return Value{};
  });
  vm.method(kPlatform, "showWebView", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[0].bits;
    vm.postAfter(std::chrono::milliseconds(50), [&vm, self, pointer] {
      vm.callNative(kPlatform, "onShowWebViewComplete", self, {pointer, 0, vm.string("WebView unavailable")});
    });
    return Value{};
  });
  // Google's consent (UMP): no form needed here
  vm.method(kPlatform, "requestCMPConsentInfo", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[0].bits;
    vm.postAfter(std::chrono::milliseconds(50), [&vm, self, pointer] {
      vm.callNative(kPlatform, "onRequestCMPConsentInfoComplete", self, {pointer, 0});
    });
    return Value{};
  });
  vm.method(kPlatform, "showCMPConsentForm", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[0].bits;
    vm.postAfter(std::chrono::milliseconds(50), [&vm, self, pointer] {
      auto empty = [&vm] { return vm.string(""); };
      vm.callNative(kPlatform, "onShowCMPConsentFormComplete", self, {pointer, 0, empty(), empty(), empty(), empty(), 0});
    });
    return Value{};
  });
  // HTTP of the Glu services: no server answers them, offline (code 0, nothing)
  vm.method(kPlatform, "sendHTTPRequest", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[5].bits;
    vm.post([&vm, self, pointer] {
      auto none = vm.make({"[B", PrimitiveArray{'B', {}}, {}});
      vm.callNative(kPlatform, "onHTTPResponse", self, {pointer, 0, none, makeMap(vm, {})});
    });
    return Value{};
  });
  vm.method(kPlatform, "downloadFile", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto pointer = a[3].bits;
    vm.post([&vm, self, pointer] { vm.callNative(kPlatform, "onDownloadResponse", self, {pointer, 0, vm.string("")}); });
    return Value{};
  });
  vm.method(kPlatform, "readSharedProperty", "", answer({}));
  vm.method(kPlatform, "getFromStringStore", "", [store](Vm& vm, Handle, std::span<const Value> a) {
    std::lock_guard guard(store->first);
    auto found = a.empty() ? store->second.end() : store->second.find(textOf(vm, a[0]));
    return Value::handle(found == store->second.end() ? 0 : found->second);
  });
  vm.method(kPlatform, "setToStringStore", "", [store](Vm& vm, Handle, std::span<const Value> a) {
    if (a.size() < 2) return Value{};
    std::lock_guard guard(store->first);
    store->second[textOf(vm, a[0])] = a[1].bits;
    return Value{};
  });
  // readProperties(name, keys): [key, value, key, value...] of the keys the file has
  vm.method(kPlatform, "readProperties", "", [prefs](Vm& vm, Handle, std::span<const Value> a) {
    std::vector<Handle> out;
    if (a.size() >= 2) {
      auto data = prefs->load(textOf(vm, a[0]));
      auto* keys = vm.object(a[1].bits);
      auto* list = keys == nullptr ? nullptr : std::get_if<std::vector<Handle>>(&keys->data);
      for (Handle key : list == nullptr ? std::vector<Handle>{} : *list) {
        auto name = vm.text(key);
        if (!name || !data.contains(*name)) continue;
        out.push_back(key);
        const auto& value = data[*name];
        out.push_back(value.is_string() ? vm.string(value.get<std::string>()) : 0);
      }
    }
    return Value::handle(vm.make({"[Ljava/lang/String;", std::move(out), {}}));
  });
  // writeProperties(name, [key, value, ...])
  vm.method(kPlatform, "writeProperties", "", [prefs](Vm& vm, Handle, std::span<const Value> a) {
    if (a.size() < 2) return Value{};
    auto name = textOf(vm, a[0]);
    auto data = prefs->load(name);
    auto* pairs = vm.object(a[1].bits);
    auto* list = pairs == nullptr ? nullptr : std::get_if<std::vector<Handle>>(&pairs->data);
    for (std::size_t i = 0; list != nullptr && i + 1 < list->size(); i += 2) {
      auto key = vm.text((*list)[i]);
      if (!key) continue;
      auto value = vm.text((*list)[i + 1]);
      data[*key] = value ? nlohmann::json(*value) : nlohmann::json(nullptr);
    }
    prefs->save(name, data);
    return Value{};
  });
}

void installAds(Vm& vm, bool rewardedVideos) {
  vm.method(kBridge, "<init>", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    if (auto* o = vm.object(self); o != nullptr && !a.empty()) o->fields["ptr"] = a[0];
    return Value{};
  });
  vm.method(kBridge, "createGluAds", "", [](Vm& vm, Handle self, std::span<const Value>) {
    return Value::handle(vm.make({kAds, {}, {{"bridge", Value::handle(self)}}}));
  });
  vm.method(kBridge, "setAdvertisingListener", "", answer({}));
  // one placement event to the game: the bridge's native with its pointer
  auto event = [](Vm& vm, Handle ads, const std::string& type, const std::string& placement,
                  const std::string& name, const std::string& error) {
    auto* o = vm.object(ads);
    if (o == nullptr) return;
    auto bridge = o->fields["bridge"].bits;
    auto* b = vm.object(bridge);
    auto pointer = b == nullptr ? 0 : b->fields["ptr"].bits;
    // (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;J)V
    vm.callNative(kBridge, "onPlacementEvent", bridge,
                  {pointer, vm.string(type), vm.string(placement), vm.string(name),
                   error.empty() ? 0 : vm.string(error), 0, 0});
  };
  vm.method(kAds, "load", "",
            [rewardedVideos, event](Vm& vm, Handle self, std::span<const Value> a) {
              auto type = a.empty() ? std::string() : textOf(vm, a[0]);
              auto placement = a.size() < 2 ? std::string() : textOf(vm, a[1]);
              vm.post([&vm, self, type, placement, rewardedVideos, event] {
                event(vm, self, type, placement, "loadStarted", "");
                event(vm, self, type, placement, "loadFinished", rewardedVideos ? "" : "no fill");
              });
              return Value{};
            });
  vm.method(kAds, "isLoaded", "", answer(Value::of(rewardedVideos ? 1 : 0)));
  auto reward = [](Vm& vm, const std::string& type, const std::string& placement) {
    return vm.make({"csdk/gluads/Reward",
                    {},
                    {{"identifier", Value::handle(vm.string("reward"))},
                     {"placement", Value::handle(vm.string(placement))},
                     {"advertisementType", Value::handle(vm.string(type))},
                     {"item", Value::handle(vm.string(""))},
                     {"amount", Value::of(1)}}});
  };
  vm.method(kAds, "show", "",
            [rewardedVideos, event, reward](Vm& vm, Handle self, std::span<const Value> a) {
              auto type = a.empty() ? std::string() : textOf(vm, a[0]);
              auto placement = a.size() < 2 ? std::string() : textOf(vm, a[1]);
              vm.post([&vm, self, type, placement, rewardedVideos, event, reward] {
                if (!rewardedVideos) {
                  event(vm, self, type, placement, "showFailed", "no fill");
                  return;
                }
                vm.log("rewarded video for " + type + "/" + placement + ": granted at once");
                event(vm, self, type, placement, "showStarted", "");
                auto* o = vm.object(self);
                auto bridge = o == nullptr ? 0 : o->fields["bridge"].bits;
                auto* b = vm.object(bridge);
                auto granted = reward(vm, type, placement);
                auto* r = vm.object(granted);
                // (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;)V
                vm.callNative(kBridge, "onRewardReceived", bridge,
                              {b == nullptr ? 0 : b->fields["ptr"].bits,
                               r->fields["identifier"].bits, r->fields["placement"].bits,
                               r->fields["advertisementType"].bits, 1, r->fields["item"].bits});
                event(vm, self, type, placement, "showFinished", "");
              });
              return Value{};
            });
  vm.method(kAds, "getReward", "",
            [rewardedVideos, reward](Vm& vm, Handle, std::span<const Value> a) {
              if (!rewardedVideos || a.size() < 2) return Value{};
              return Value::handle(reward(vm, textOf(vm, a[0]), textOf(vm, a[1])));
            });
  for (const char* name : {"discard", "setUserIdentifier", "setCustomProperties",
                           "onAdvertisementImpression", "onAdvertisementClick"}) {
    vm.method(kAds, name, "", answer({}));
  }
}

void installSwitchedOff(Vm& vm) {
  for (const char* factory :
       {"com/glu/plugins/gluanalytics/AnalyticsFactory", "csdk/glucustomersupport/NativeBridge"}) {
    vm.method(factory, "<init>", "", answer({}));
  }
  vm.method("com/glu/plugins/gluanalytics/AnalyticsFactory", "createAnalytics", "", answer({}));
  vm.method("csdk/glucustomersupport/NativeBridge", "createCustomerSupport", "", answer({}));
  // the game still calls the objects it did not get: the calls reach java/lang/Object
  vm.method("java/lang/Object", "setUserIdentifier", "", answer({}));
  vm.method("java/lang/Object", "login", "", answer({}));
  vm.method("java/lang/Object", "getCustomProperties", "",
            [](Vm& vm, Handle, std::span<const Value>) { return Value::handle(makeMap(vm, {})); });
  vm.method("java/lang/Object", "getAnalyticsDeviceIdentifier", "", text(""));
  vm.setStatic("csdk/glucustomersupport/Consts", "LOGIN_INFO_USERID",
               Value::handle(vm.string("userId")));
  vm.setStatic("csdk/glucustomersupport/Consts", "LOGIN_INFO_NAME",
               Value::handle(vm.string("name")));
}

}  // namespace

void installGlu(Vm& vm, const Services& services) {
  installPlatform(vm, services);
  installAds(vm, services.rewardedVideos);
  installSwitchedOff(vm);
}

}  // namespace rr3::engine::jni
