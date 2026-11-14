// com.firemonkeys.cloudcellapi: CloudCell's Java side, as the reference answers it. HttpRequest hands
// each request to the server bridge; a request the bridge cannot answer fails after 1.5 seconds, as a
// dead host does on a real network (answering at once makes the downloader retry without pause).
// GetInfo tells of the desktop; Facebook, Google Play and the account manager stay signed out.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "engine/jni/classes/Classes.h"

#include <stb_image.h>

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

constexpr std::string_view kAvatarUrl = "https://avatars.rr3.local/";
constexpr std::string_view kLocalToken = "rr3-local-token";

// the driver's picture for the driver's own id; any other player has none here
std::optional<HttpResponse> avatar(const CloudCellServices& services, const std::string& url) {
  auto uid = url.substr(kAvatarUrl.size());
  if (uid.ends_with(".png")) uid.resize(uid.size() - 4);
  if (uid != services.driverId || services.driverPicture.empty()) {
    return HttpResponse{404, {}, {}};
  }
  return HttpResponse{200, {{"Content-Type", "image/png"}}, services.driverPicture};
}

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
    auto response = r->url.starts_with(kAvatarUrl) ? avatar(s->services, r->url)
                     : s->services.http ? s->services.http(r->method, r->url, r->headers, r->body)
                                        : std::nullopt;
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

void installWorkers(Vm& vm, const std::shared_ptr<State>& s) {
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

  // Facebook is how the game shows a player's picture (its avatar cache asks for a URL, downloads it
  // and decodes it). With a driver picture the game sees a Facebook session for the driver, and the
  // picture is answered at kAvatarUrl on the PC itself. Nothing goes to Facebook.
  const auto fb = cls("FacebookWorker");
  const bool withPicture = !s->services.driverName.empty() && !s->services.driverPicture.empty();
  const auto string = [](Vm& v, std::string_view text) -> std::uint64_t {
    return text.empty() ? Handle{0} : v.string(std::string(text));
  };
  for (const char* name : {"Constructor", "setAutoInitEnabled", "setAutoLogAppEventsEnabled"}) {
    vm.method(fb, name, "", nothing());
  }
  vm.method(fb, "GetSessionValid", "", constant(Value::of(withPicture ? 1 : 0)));
  vm.method(fb, "IsNativeAppInstalled", "", constant(Value::of(0)));
  vm.method(fb, "GetAccessToken", "", [withPicture, string](Vm& v, Handle, std::span<const Value>) {
    return Value::handle(withPicture ? string(v, kLocalToken) : 0);
  });
  vm.method(fb, "Login", "", [fb, s, withPicture, string](Vm& v, Handle self, std::span<const Value> a) {
    auto p1 = a[2].bits;
    auto p2 = a[3].bits;
    v.post([&v, fb, s, withPicture, string, self, p1, p2] {
      if (withPicture) {
        const auto& d = s->services;
        v.callNative(fb, "LoginCallback", self,
                     {string(v, d.driverId), string(v, d.driverName), string(v, d.driverName), string(v, " "),
                      string(v, kLocalToken), p1, p2});
      } else {
        v.callNative(fb, "LoginCallback", self, {0, 0, 0, 0, 0, p1, p2});
      }
    });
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
    vm.method(fb, name, "", [fb, callback, withPicture](Vm& v, Handle self, std::span<const Value> a) {
      auto p1 = a[1].bits;
      auto p2 = a[2].bits;
      v.post([&v, fb, callback, withPicture, self, p1, p2] {
        v.callNative(fb, callback, self, {withPicture ? 1U : 0U, p1, p2});
      });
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
  // LoadAvatarUrl(pointer, uid, big): the URL the game then downloads
  vm.method(fb, "LoadAvatarUrl", "", [fb](Vm& v, Handle self, std::span<const Value> a) {
    auto ptr = a[0].bits;
    auto url = std::string(kAvatarUrl) + v.text(a[1].bits).value_or("") + ".png";
    v.post([&v, fb, self, ptr, url] { v.callNative(fb, "LoadAvatarUrlCallback", self, {1, v.string(url), ptr}); });
    return Value{};
  });
  // DecodeAvatar(bytes, length): the downloaded picture as RGBA pixels, as Android's BitmapFactory
  vm.method(fb, "DecodeAvatar", "", [fb](Vm& v, Handle, std::span<const Value> a) {
    Object info{fb + "$AvatarInfo", {}, {}};
    info.fields["nWidth"] = Value::of(0);
    info.fields["nHeight"] = Value::of(0);
    info.fields["nChannels"] = Value::of(4);
    info.fields["data"] = Value::handle(0);
    auto* o = v.object(a[0].bits);
    auto* bytes = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
    if (bytes != nullptr) {
      auto size = std::min<std::size_t>(bytes->bytes.size(), static_cast<std::size_t>(std::max(a[1].asInt(), 0)));
      int w = 0;
      int h = 0;
      int channels = 0;
      std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
          stbi_load_from_memory(bytes->bytes.data(), static_cast<int>(size), &w, &h, &channels, 4), &stbi_image_free);
      if (pixels) {
        auto count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4;
        info.fields["nWidth"] = Value::of(w);
        info.fields["nHeight"] = Value::of(h);
        info.fields["data"] = Value::handle(
            v.make({"[B", PrimitiveArray{'B', std::vector<std::uint8_t>(pixels.get(), pixels.get() + count)}, {}}));
      } else {
        v.log("avatar could not be decoded");
      }
    }
    return Value::handle(v.make(std::move(info)));
  });

  // Google Play: with the career's driver name the game sees a signed-in player of that name (instead
  // of "Guest"), else no player; the initial phase is complete either way
  const auto gp = cls("GooglePlayWorker");
  const bool signedIn = !s->services.driverName.empty();
  vm.method(gp, "Constructor", "", nothing());
  vm.method(gp, "GetSessionValid", "", constant(Value::of(signedIn ? 1 : 0)));
  vm.method(gp, "GetLoginInProgress", "", constant(Value::of(0)));
  auto changed = std::make_shared<std::atomic<bool>>(signedIn);
  vm.method(gp, "GetSessionChanged", "",
            [changed](Vm&, Handle, std::span<const Value>) { return Value::of(changed->exchange(false) ? 1 : 0); });
  vm.method(gp, "IsInitialPhaseComplete", "", constant(Value::of(1)));
  for (const char* name : {"GetGooglePlayName", "GetGooglePlusName"}) {
    vm.method(gp, name, "", [s, string](Vm& v, Handle, std::span<const Value>) {
      return Value::handle(v.string(s->services.driverName));
    });
  }
  for (const char* name : {"GetGooglePlayId", "GetGooglePlusId"}) {
    vm.method(gp, name, "", [s, signedIn](Vm& v, Handle, std::span<const Value>) {
      return Value::handle(v.string(signedIn ? s->services.driverId : ""));
    });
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
  installWorkers(vm, state);
}

}  // namespace rr3::engine::jni
