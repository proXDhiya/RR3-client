// com.firemonkeys.cloudcellapi: CloudCell's Java side, as the reference answers it. HttpRequest hands
// each request to the server bridge; a request the bridge cannot answer fails after 1.5 seconds, as a
// dead host does on a real network (answering at once makes the downloader retry without pause).
// GetInfo tells of the desktop; Facebook, Google Play and the account manager stay signed out.
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

constexpr const char* kCc = "com/firemonkeys/cloudcellapi";
constexpr std::chrono::milliseconds kUnreachable{1500};
constexpr std::size_t kSmallestRead = 1024;
constexpr std::int64_t kFailedStatus = 400;

struct Request {
  std::string method;
  std::string url;
  std::vector<std::uint8_t> body;
  std::size_t readCap = kSmallestRead;
  std::uint64_t pointer = 0;
  bool failOnError = false;
  std::vector<std::pair<std::string, std::string>> headers;
  bool closed = false;
};

struct State {
  std::mutex lock;
  CloudCellServices services;
  std::map<Handle, std::shared_ptr<Request>> requests;
};

Method constant(Value v) {
  return [v](Vm&, Handle, std::span<const Value>) { return v; };
}
Method text(const std::string& s) {
  return [s](Vm& vm, Handle, std::span<const Value>) { return Value::handle(vm.string(s)); };
}
Method nothing() {
  return [](Vm&, Handle, std::span<const Value>) { return Value{}; };
}

std::string cls(const char* name) { return std::string(kCc) + "/" + name; }

// the answer of the bridge, delivered through the request's native callbacks
void deliver(Vm& vm, Handle self, const Request& r, const HttpResponse& response) {
  const auto http = cls("HttpRequest");
  std::vector<std::pair<Handle, Handle>> entries;
  entries.reserve(response.headers.size());
  for (const auto& [name, value] : response.headers) {
    entries.emplace_back(vm.string(name), makeList(vm, {vm.string(value)}));
  }
  auto headers = vm.make({"java/util/HashMap", std::move(entries), {}});
  vm.callNative(http, "headerCallback", self, {r.pointer, response.body.size(), headers});
  for (std::size_t at = 0; at < response.body.size(); at += r.readCap) {
    auto end = std::min(response.body.size(), at + r.readCap);
    std::vector<std::uint8_t> chunk(response.body.begin() + static_cast<std::ptrdiff_t>(at),
                                    response.body.begin() + static_cast<std::ptrdiff_t>(end));
    auto size = chunk.size();
    auto array = vm.make({"[B", PrimitiveArray{'B', std::move(chunk)}, {}});
    vm.callNative(http, "dataCallback", self, {r.pointer, array, size});
  }
  auto status = static_cast<std::uint64_t>(response.status);
  bool failed = response.status >= kFailedStatus && r.failOnError;
  vm.callNative(http, failed ? "errorCallback" : "completeCallback", self, {r.pointer, status});
}

void installHttp(Vm& vm, const std::shared_ptr<State>& s) {
  const auto http = cls("HttpRequest");
  vm.method(http, "<init>", "", nothing());
  // init(userAgent, method, url, data, readCap, pointer, failOnError, serverTime, ssl, headers, timeout)
  vm.method(http, "init", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    auto r = std::make_shared<Request>();
    r->method = v.text(a[1].bits).value_or("GET");
    r->url = v.text(a[2].bits).value_or("");
    if (auto* o = v.object(a[3].bits)) {
      if (auto* bytes = std::get_if<PrimitiveArray>(&o->data)) r->body = bytes->bytes;
    }
    r->readCap = std::max<std::size_t>(static_cast<std::size_t>(std::max(a[4].asInt(), 0)), kSmallestRead);
    r->pointer = a[5].bits;
    r->failOnError = a[6].asInt() != 0;
    std::lock_guard guard(s->lock);
    s->requests[self] = r;
    return Value{};
  });
  vm.method(http, "addHeader", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    std::lock_guard guard(s->lock);
    auto found = s->requests.find(self);
    if (found != s->requests.end()) {
      found->second->headers.emplace_back(v.text(a[0].bits).value_or(""), v.text(a[1].bits).value_or(""));
    }
    return Value{};
  });
  vm.method(http, "post", "", [s, http](Vm& v, Handle self, std::span<const Value>) {
    std::shared_ptr<Request> r;
    {
      std::lock_guard guard(s->lock);
      auto found = s->requests.find(self);
      if (found == s->requests.end()) return Value{};
      r = found->second;
    }
    auto response = s->services.http ? s->services.http(r->method, r->url, r->headers, r->body) : std::nullopt;
    if (response) {
      v.post([&v, self, r, response] {
        if (!r->closed) deliver(v, self, *r, *response);
      });
    } else {
      v.log("HTTP " + r->method + " " + r->url + ": unreachable");
      v.postAfter(kUnreachable, [&v, self, r, http] {
        if (!r->closed) v.callNative(http, "errorCallback", self, {r->pointer, 0});
      });
    }
    return Value{};
  });
  for (const char* name : {"shutdown", "close"}) {
    vm.method(http, name, "", [s](Vm&, Handle self, std::span<const Value>) {
      std::lock_guard guard(s->lock);
      auto found = s->requests.find(self);
      if (found != s->requests.end()) {
        found->second->closed = true;
        s->requests.erase(found);
      }
      return Value{};
    });
  }
  vm.method(http, "isClosed", "", [s](Vm&, Handle self, std::span<const Value>) {
    std::lock_guard guard(s->lock);
    return Value::of(s->requests.contains(self) ? 0 : 1);
  });
  vm.method(http, "setClosedBySSLCheck", "", nothing());
}

void installInfo(Vm& vm, const CloudCellServices& services) {
  const auto info = cls("util/GetInfo");
  for (const char* name : {"GetIsChinaBuild", "GetIsRunningOnTv", "GetAdvertisingEnabled", "GetIsAmazonDevice"}) {
    vm.method(info, name, "", constant(Value::of(0)));
  }
  vm.method(info, "IsInitialized", "", constant(Value::of(1)));
  vm.method(info, "GetBuildVersion", "", text("14.0.1"));
  vm.method(info, "GetDeviceFirmwareVersion", "", text("13"));
  vm.method(info, "GetPackageName", "", text("com.ea.games.r3_row"));
  vm.method(info, "GetDeviceModel", "", text("RR3 Desktop"));
  vm.method(info, "GetDeviceMacAddress", "", text("02:00:00:00:00:00"));
  vm.method(info, "GetDeviceUID", "", text(services.deviceUid));
  vm.method(info, "GetAdvertisingID", "", text("00000000-0000-0000-0000-000000000000"));
  vm.method(info, "GetLocalIp", "", text("127.0.0.1"));
  constexpr std::int64_t kFullVolume = 100;
  vm.method(info, "GetVolume", "", constant(Value::of(kFullVolume)));
}

void installWorkers(Vm& vm) {
  for (const char* name : {"AndroidAccountManager", "AppPromptManager", "UserInterfaceManager", "FacebookWorker",
                           "GooglePlayWorker", "CC_Component", "Logging", "AndroidAssetManagerService"}) {
    vm.method(cls(name), "<init>", "", nothing());
  }
  vm.method(cls("Logging"), "enableLogging", "", nothing());
  vm.method(cls("Logging"), "enableDebugLogging", "", nothing());
  vm.method(cls("CC_Component"), "getNetworkConnectivity", "", constant(Value::of(1)));  // connected
  vm.method(cls("CC_Component"), "canCallSuspendResume", "", nothing());
  vm.method(cls("AndroidAccountManager"), "Constructor", "", nothing());
  vm.method(cls("AppPromptManager"), "DisplayRateAppDialog", "", nothing());  // no store to rate in

  // Facebook: no session, every request answered on the UI thread as failed
  const auto fb = cls("FacebookWorker");
  for (const char* name : {"Constructor", "setAutoInitEnabled", "setAutoLogAppEventsEnabled"}) {
    vm.method(fb, name, "", nothing());
  }
  vm.method(fb, "GetSessionValid", "", constant(Value::of(0)));
  vm.method(fb, "IsNativeAppInstalled", "", constant(Value::of(0)));
  vm.method(fb, "GetAccessToken", "", constant(Value::handle(0)));
  vm.method(fb, "Login", "", [fb](Vm& v, Handle self, std::span<const Value> a) {
    auto p1 = a[2].bits;
    auto p2 = a[3].bits;
    v.post([&v, fb, self, p1, p2] { v.callNative(fb, "LoginCallback", self, {0, 0, 0, 0, 0, p1, p2}); });
    return Value{};
  });
  vm.method(fb, "Logout", "", [fb](Vm& v, Handle self, std::span<const Value> a) {
    auto p1 = a[0].bits;
    auto p2 = a[1].bits;
    v.post([&v, fb, self, p1, p2] { v.callNative(fb, "LogoutCallback", self, {p1, p2}); });
    return Value{};
  });
  for (const char* name : {"PermissionCheck", "PermissionGrant"}) {
    std::string callback = std::string(name) + "Callback";
    vm.method(fb, name, "", [fb, callback](Vm& v, Handle self, std::span<const Value> a) {
      auto p1 = a[1].bits;
      auto p2 = a[2].bits;
      v.post([&v, fb, callback, self, p1, p2] { v.callNative(fb, callback, self, {0, p1, p2}); });
      return Value{};
    });
  }
  vm.method(fb, "LoadFriendVector", "", [fb](Vm& v, Handle self, std::span<const Value> a) {
    auto p1 = a[0].bits;
    auto p2 = a[1].bits;
    v.post([&v, fb, self, p1, p2] {
      auto none = [&v] { return v.make({"[Ljava/lang/String;", std::vector<Handle>{}, {}}); };
      v.callNative(fb, "LoadFriendVectorCallback", self, {1, none(), none(), p1, p2});
    });
    return Value{};
  });

  // Google Play: unavailable offline; the initial phase is complete and the session never changes
  const auto gp = cls("GooglePlayWorker");
  vm.method(gp, "Constructor", "", nothing());
  for (const char* name : {"GetSessionValid", "GetSessionChanged", "GetLoginInProgress"}) {
    vm.method(gp, name, "", constant(Value::of(0)));
  }
  vm.method(gp, "IsInitialPhaseComplete", "", constant(Value::of(1)));
  for (const char* name : {"GetGooglePlayName", "GetGooglePlusName", "GetGooglePlayId", "GetGooglePlusId"}) {
    vm.method(gp, name, "", text(""));
  }
  vm.method(gp, "UnlockAchievement", "", nothing());
  vm.method(gp, "LoadFriendVector", "", [gp](Vm& v, Handle self, std::span<const Value> a) {
    auto ptr = a[0].bits;
    v.post([&v, gp, self, ptr] {
      auto none = [&v] { return v.make({"[Ljava/lang/String;", std::vector<Handle>{}, {}}); };
      v.callNative(gp, "LoadFriendVectorCallback", self, {1, none(), none(), ptr});
    });
    return Value{};
  });
  vm.method(gp, "LoadProfile", "", [gp](Vm& v, Handle self, std::span<const Value> a) {
    auto ptr = a[1].bits;
    v.post([&v, gp, self, ptr] {
      v.callNative(gp, "LoadProfileCallback", self, {0, v.make({"[Ljava/lang/String;", std::vector<Handle>{}, {}}), ptr});
    });
    return Value{};
  });
  vm.method(gp, "LoadAvatar", "", [gp](Vm& v, Handle self, std::span<const Value> a) {
    auto ptr = a[1].bits;
    v.post([&v, gp, self, ptr] { v.callNative(gp, "LoadAvatarCallbackFunc", self, {0, 0, ptr}); });
    return Value{};
  });
}

}  // namespace

void installCloudCell(Vm& vm, CloudCellServices services) {
  auto state = std::make_shared<State>();
  state->services = std::move(services);
  installHttp(vm, state);
  installInfo(vm, state->services);
  installWorkers(vm);
}

}  // namespace rr3::engine::jni
