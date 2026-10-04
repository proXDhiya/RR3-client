// EA's Nimble SDK, Java side. The game registers its C++ components, calls Base.setupNimble() and
// waits for Java to run the components' lifecycle and broadcast the startup notifications. EA's
// servers are gone, so the startup finishes as on a phone with no connection: "requests finished"
// with result "0". Everything runs on the UI queue, as Nimble's worker thread does.
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

constexpr const char* kComponent =
    "com/ea/nimble/bridge/NimbleCppComponentRegistrar$NimbleCppComponent";
constexpr const char* kRegistrar = "com/ea/nimble/bridge/NimbleCppComponentRegistrar";
constexpr const char* kLifecycle = "com/ea/nimble/bridge/NimbleCppApplicationLifeCycle";
constexpr const char* kCallback = "com/ea/nimble/bridge/BaseNativeCallback";
constexpr const char* kStarted = "nimble.environment.notification.startup_requests_started";
constexpr const char* kFinished = "nimble.environment.notification.startup_requests_finished";
constexpr std::int64_t kAgeCompliant = 1;
constexpr std::int64_t kLogThreshold = 600;
constexpr std::int64_t kProduction = 2;
constexpr std::int64_t kNetworkOk = 3;  // UNKNOWN NONE DEAD OK

struct State {
  std::mutex lock;
  std::vector<Handle> components;                        // registration order
  std::map<std::string, std::vector<Handle>> receivers;  // action: receivers
  std::map<std::string, Handle> persistence;             // component name: its store
  bool setupDone = false;
  Handle lifecycle = 0;
};

Method answer(Value value) {
  return [value](Vm&, Handle, std::span<const Value>) { return value; };
}

Method text(std::string value) {
  return [value = std::move(value)](Vm& vm, Handle, std::span<const Value>) {
    return Value::handle(vm.string(value));
  };
}

void step(Vm& vm, Handle component, const char* name) {
  vm.callNative(kComponent, name, component, {});
}

// LocalBroadcastManager.sendBroadcast: each BaseNativeCallback registered for the action hears
// nativeCallback(id, [action, extras]) on the UI queue
void broadcast(Vm& vm, const std::shared_ptr<State>& state, const std::string& action,
               const std::vector<std::pair<std::string, std::string>>& extras) {
  std::vector<Handle> receivers;
  {
    std::lock_guard guard(state->lock);
    receivers = state->receivers[action];
  }
  for (Handle receiver : receivers) {
    auto* o = vm.object(receiver);
    if (o == nullptr || o->className != kCallback || !o->fields.contains("m_id")) continue;
    auto id = o->fields["m_id"].bits;
    vm.post([&vm, id, action, extras] {
      std::vector<Handle> items{vm.string(action), makeMap(vm, extras)};
      auto arguments = vm.make({"[Ljava/lang/Object;", std::move(items), {}});
      vm.callNative(kCallback, "nativeCallback", vm.classHandle(kCallback), {id, arguments});
    });
  }
}

void installLifecycle(Vm& vm, const std::shared_ptr<State>& state) {
  vm.superclass(kComponent, "com/ea/nimble/Component");
  vm.superclass(kLifecycle, "com/ea/nimble/Component");
  vm.superclass(kCallback, "android/content/BroadcastReceiver");
  vm.method(kRegistrar, "register", "", [state](Vm& vm, Handle, std::span<const Value> a) {
    auto component = vm.make({kComponent, {}, {{"m_componentId", a.empty() ? Value{} : a[0]}}});
    bool late = false;
    {
      std::lock_guard guard(state->lock);
      state->components.push_back(component);
      late = state->setupDone;
    }
    if (late) {
      vm.post([&vm, component] {
        step(vm, component, "setup");
        step(vm, component, "restore");
        step(vm, component, "resume");
      });
    }
    return Value{};
  });
  vm.method(kComponent, "getComponentId", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* o = vm.object(self);
    return o == nullptr ? Value{} : o->fields["m_componentId"];
  });
  vm.method(kRegistrar, "getComponentId", "", [](Vm& vm, Handle, std::span<const Value> a) {
    auto* o = a.empty() ? nullptr : vm.object(a[0].bits);
    return o == nullptr ? Value{} : o->fields["m_componentId"];
  });
  // BaseCore.setup(): components setup, restore, app launch, resume, then the offline startup
  vm.method(
      "com/ea/nimble/Base", "setupNimble", "", [state](Vm& vm, Handle, std::span<const Value>) {
        vm.post([&vm, state] {
          std::vector<Handle> components;
          {
            std::lock_guard guard(state->lock);
            state->setupDone = true;
            if (state->lifecycle == 0) state->lifecycle = vm.make({kLifecycle, {}, {}});
            components = state->components;
          }
          vm.log("Nimble setup with " + std::to_string(components.size()) + " components");
          for (Handle c : components) step(vm, c, "setup");
          for (Handle c : components) step(vm, c, "restore");
          vm.callNative(kLifecycle, "onApplicationLaunch", state->lifecycle, {makeMap(vm, {})});
          for (Handle c : components) step(vm, c, "resume");
          vm.callNative(kLifecycle, "onApplicationResume", state->lifecycle, {makeMap(vm, {})});
          broadcast(vm, state, kStarted, {{"result", "1"}});
          broadcast(vm, state, kFinished,
                    {{"result", "0"}, {"error", "Error(NETWORK_UNREACHABLE): offline"}});
        });
        return Value{};
      });
  vm.method("com/ea/nimble/Base", "teardownNimble", "", answer({}));
  vm.method("com/ea/nimble/Utility", "registerReceiver", "",
            [state](Vm& vm, Handle, std::span<const Value> a) {
              if (a.size() < 2) return Value{};
              std::lock_guard guard(state->lock);
              state->receivers[vm.text(a[0].bits).value_or("")].push_back(a[1].bits);
              return Value{};
            });
  vm.method("com/ea/nimble/Utility", "unregisterReceiver", "",
            [state](Vm&, Handle, std::span<const Value> a) {
              if (a.empty()) return Value{};
              std::lock_guard guard(state->lock);
              for (auto& [action, list] : state->receivers) std::erase(list, a[0].bits);
              return Value{};
            });
  vm.method(
      "com/ea/nimble/Utility", "sendBroadcast", "",
      [state](Vm& vm, Handle, std::span<const Value> a) {
        if (a.empty()) return Value{};
        std::vector<std::pair<std::string, std::string>> extras;
        if (a.size() > 1) {
          if (auto* map = vm.object(a[1].bits)) {
            if (auto* entries = std::get_if<std::vector<std::pair<Handle, Handle>>>(&map->data)) {
              for (const auto& [k, v] : *entries)
                extras.emplace_back(vm.text(k).value_or(""), vm.text(v).value_or(""));
            }
          }
        }
        broadcast(vm, state, vm.text(a[0].bits).value_or(""), extras);
        return Value{};
      });
  vm.method(kCallback, "<init>", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    if (auto* o = vm.object(self); o != nullptr && !a.empty()) o->fields["m_id"] = a[0];
    return Value{};
  });
  vm.method("com/ea/nimble/Utility", "readFile", "", answer({}));
}

// getComponent() of a Nimble class: always the same object of its interface
void component(Vm& vm, const std::string& className, const std::string& interface) {
  auto object = std::make_shared<Handle>(0);
  vm.method("com/ea/nimble/" + className, "getComponent", "",
            [object, interface](Vm& vm, Handle, std::span<const Value>) {
              if (*object == 0) *object = vm.make({"com/ea/nimble/" + interface, {}, {}});
              return Value::handle(*object);
            });
}

void installEnvironment(Vm& vm, const Services& services, const std::shared_ptr<State>& state) {
  component(vm, "ApplicationEnvironment", "IApplicationEnvironment");
  component(vm, "Log", "ILog");
  component(vm, "SynergyEnvironment", "ISynergyEnvironment");
  component(vm, "SynergyIdManager", "ISynergyIdManager");
  component(vm, "Network", "INetwork");
  component(vm, "mtx/NimbleMTX", "mtx/INimbleMTX");

  const std::string e = "com/ea/nimble/IApplicationEnvironment";
  vm.method(e, "getAgeCompliance", "", answer(Value::of(kAgeCompliant)));  // no age gate on a PC
  vm.method(e, "getApplicationName", "", text("Real Racing 3"));
  vm.method(e, "getApplicationVersion", "", text(services.appVersion));
  vm.method(e, "getApplicationBundleId", "", text("com.ea.games.r3_row"));
  vm.method(e, "getApplicationLanguageCode", "", text("en"));
  vm.method(e, "getShortApplicationLanguageCode", "", text("en"));
  vm.method(e, "getDeviceString", "", text("desktop"));
  vm.method(e, "getCarrier", "", text(""));
  vm.method(e, "getGameSpecifiedPlayerId", "", answer({}));
  vm.method(e, "isAppCracked", "", answer(Value::of(0)));
  vm.method(e, "isDeviceRooted", "", answer(Value::of(0)));
  vm.method(e, "getDocumentPath", "", text("/data/data/com.ea.games.r3_row/files"));
  vm.method(e, "getCachePath", "", text("/data/data/com.ea.games.r3_row/cache"));
  vm.method(e, "getTempPath", "", text("/data/data/com.ea.games.r3_row/cache"));
  vm.method(e, "getPlayerIdMap", "",
            [](Vm& vm, Handle, std::span<const Value>) { return Value::handle(makeMap(vm, {})); });
  vm.method(e, "getParameter", "", [](Vm& vm, Handle, std::span<const Value> a) {
    return Value::handle(!a.empty() && vm.text(a[0].bits) == "systemVersion" ? vm.string("13") : 0);
  });
  vm.method("com/ea/nimble/ApplicationEnvironment", "isMainApplicationRunning", "",
            answer(Value::of(1)));
  vm.method("com/ea/nimble/ApplicationEnvironment", "isMainApplicationActive", "",
            answer(Value::of(1)));

  const std::string l = "com/ea/nimble/ILog";
  vm.method(l, "setThresholdLevel", "", answer({}));
  vm.method(l, "getThresholdLevel", "", answer(Value::of(kLogThreshold)));
  vm.method(l, "writeWithTitle", "", answer({}));
  vm.method(l, "writeWithSource", "", answer({}));

  const std::string s = "com/ea/nimble/ISynergyEnvironment";
  vm.method(s, "getEADeviceId", "", text(services.deviceUid));
  for (const char* empty : {"getSynergyId", "getProductId", "getSellId", "getGosMdmAppKey",
                            "getNexusClientId", "getEAHardwareId", "getTrackingSessionId"}) {
    vm.method(s, empty, "", text(""));
  }
  vm.method(s, "isDataAvailable", "", answer(Value::of(0)));
  vm.method(s, "isUpdateInProgress", "", answer(Value::of(0)));
  vm.method(s, "getServerUrlWithKey", "", answer({}));
  vm.method(s, "getLatestAppVersion", "", text(services.appVersion));
  vm.method(s, "getEnvironment", "", answer(Value::of(kProduction)));
  vm.method(s, "isFeatureDisabled", "", answer(Value::of(1)));  // telemetry features off
  vm.method("com/ea/nimble/ISynergyIdManager", "getSynergyId", "", text(""));
  vm.method("com/ea/nimble/ISynergyIdManager", "getAnonymousSynergyId", "", text(""));
  vm.superclass("com/ea/nimble/NetworkStatus", "java/lang/Enum");
  // on Wi-Fi, as the reference: the game's asset download asks before it uses a mobile network
  vm.method("com/ea/nimble/INetwork", "isNetworkWifi", "",
            [](Vm&, Handle, std::span<const Value>) { return Value::of(1); });
  vm.method("com/ea/nimble/INetwork", "getStatus", "", [](Vm& vm, Handle, std::span<const Value>) {
    return Value::handle(
        vm.make({"com/ea/nimble/NetworkStatus", {}, {{"ordinal", Value::of(kNetworkOk)}}}));
  });

  vm.method("com/ea/nimble/NimbleApplicationConfiguration", "configValueExists", "",
            answer(Value::of(0)));
  vm.method("com/ea/nimble/NimbleApplicationConfiguration", "getConfigValueAsString", "",
            [](Vm&, Handle, std::span<const Value> a) { return a.size() > 1 ? a[1] : Value{}; });
  vm.setStatic("com/ea/nimble/Global", "NIMBLE_RELEASE_VERSION",
               Value::handle(vm.string("1.63.0.2")));
  vm.setStatic("com/ea/nimble/Error", "ERROR_DOMAIN", Value::handle(vm.string("NimbleError")));
  vm.superclass("com/ea/nimble/Persistence$Storage", "java/lang/Enum");
  vm.setStatic("com/ea/nimble/Persistence$Storage", "CACHE",
               Value::handle(vm.make(
                   {"com/ea/nimble/Persistence$Storage", {}, {{"ordinal", Value::of(0)}}})));
  vm.setStatic("com/ea/nimble/Persistence$Storage", "DOCUMENT",
               Value::handle(vm.make(
                   {"com/ea/nimble/Persistence$Storage", {}, {{"ordinal", Value::of(1)}}})));
  vm.method("com/ea/nimble/Error", "<init>", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    if (auto* o = vm.object(self)) {
      const std::array<const char*, 4> names = {"domain", "code", "message", "cause"};
      for (std::size_t i = 0; i < a.size() && i < names.size(); ++i) o->fields[names.at(i)] = a[i];
    }
    return Value{};
  });

  // Persistence: one store per component, kept for the run (the game saves its own data itself)
  const std::string p = "com/ea/nimble/Persistence";
  vm.method("com/ea/nimble/PersistenceService", "getPersistenceForNimbleComponent", "",
            [state, p](Vm& vm, Handle, std::span<const Value> a) {
              auto name = a.empty() ? std::string() : vm.text(a[0].bits).value_or("");
              std::lock_guard guard(state->lock);
              auto& store = state->persistence[name];
              if (store == 0) store = vm.make({p, std::vector<std::pair<Handle, Handle>>{}, {}});
              return Value::handle(store);
            });
  vm.superclass(p, "java/util/HashMap");
  vm.method(p, "hasKey", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    return vm.callJava(self, "containsKey", a);
  });
  for (const char* getter : {"getStringValue", "getValue"}) {
    vm.method(p, getter, "", [](Vm& vm, Handle self, std::span<const Value> a) {
      return vm.callJava(self, "get", a);
    });
  }
  vm.method(p, "getBoolValue", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    return Value::of(vm.callJava(self, "get", a).bits != 0 ? 1 : 0);
  });
  vm.method(p, "setValue", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    return vm.callJava(self, "put", a);
  });
  vm.method(p, "synchronize", "", answer({}));

  const std::string mtx = "com/ea/nimble/mtx/INimbleMTX";
  vm.method(mtx, "refreshAvailableCatalogItems", "", answer({}));
  for (const char* empty :
       {"getAvailableCatalogItems", "getPurchasedItems", "getPendingTransactions"}) {
    vm.method(mtx, empty, "", [](Vm& vm, Handle, std::span<const Value>) {
      return Value::handle(makeList(vm, {}));
    });
  }
  // push notifications: no component
  vm.method("com/ea/nimble/pushtng/PushNotification", "getComponent", "", answer({}));
  vm.method("com/ea/nimble/pushtng/IPushNotification", "startAsDisabled", "", answer({}));
  vm.method("com/ea/nimble/bridge/PushTNGNativeCallback", "<init>", "", answer({}));
}

}  // namespace

void installNimble(Vm& vm, const Services& services) {
  auto state = std::make_shared<State>();
  installLifecycle(vm, state);
  installEnvironment(vm, services, state);
}

}  // namespace rr3::engine::jni
