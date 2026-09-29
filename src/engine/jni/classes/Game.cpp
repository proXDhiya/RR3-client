// The game's own Java classes: the activity and the helpers its native code asks about the phone.
// The answers describe an Android 13 phone with the app installed in its usual places, which the
// engine's Android paths serve from the player's game folder and profile.
#include <string_view>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

constexpr std::string_view kActivity = "com/firemint/realracing/MainActivity";
constexpr std::string_view kPlatform = "com/firemint/realracing/Platform";
constexpr std::string_view kInput = "com/firemint/realracing/Input";
constexpr std::string_view kNotifications = "com/firemint/realracing/LocalNotificationsCenter";

constexpr std::int64_t kApiLevel = 33;
constexpr std::int64_t kStorageMounted = 2;
constexpr std::int64_t kLandscape = 2;
constexpr std::int64_t kRotation90 = 1;
constexpr std::int64_t kInstallTimeMs = 1'700'000'000'000;

constexpr std::string_view kPackage = "com.ea.games.r3_row";
constexpr std::string_view kApkPath = "/data/app/com.ea.games.r3_row/base.apk";
constexpr std::string_view kInternalFiles = "/data/data/com.ea.games.r3_row/files";
constexpr std::string_view kExternal = "/storage/emulated/0/Android/data/com.ea.games.r3_row/files";

Method answer(Value value) {
  return [value](Vm&, Handle, std::span<const Value>) { return value; };
}

Method text(std::string value) {
  return [value = std::move(value)](Vm& vm, Handle, std::span<const Value>) {
    return Value::handle(vm.string(value));
  };
}

Method nothing() {
  return [](Vm&, Handle, std::span<const Value>) { return Value{}; };
}

}  // namespace

void installGame(Vm& vm, const Device& device) {
  std::string activity(kActivity);
  std::string platform(kPlatform);
  vm.superclass(activity, "com/firemonkeys/cloudcellapi/CC_Activity");
  vm.superclass("com/firemonkeys/cloudcellapi/CC_Activity", "android/app/Activity");
  vm.superclass("android/app/Activity", "android/content/Context");

  for (const char* constructor :
       {"com/firemint/realracing/Platform", "com/firemint/realracing/Input",
        "com/firemint/realracing/LocalNotificationsCenter"}) {
    vm.method(constructor, "<init>", "", nothing());
  }
  vm.method(platform, "getOsVersion", "", text("13"));
  vm.method(platform, "getApiLevel", "", answer(Value::of(kApiLevel)));
  vm.method(platform, "getDeviceUID", "", text(device.uid));
  vm.method(platform, "getModelID", "", text("RR3 Client"));
  vm.method(platform, "getModelName", "", text("desktop"));
  vm.method(platform, "getAppName", "", text("Real Racing 3"));
  vm.method(platform, "getAppVersion", "", text(device.appVersion));
  vm.method(platform, "getAppPath", "", text(std::string(kApkPath)));
  vm.method(platform, "getExternalStorageDir", "", text(std::string(kExternal)));
  vm.method(platform, "getExternalStorageState", "", answer(Value::of(kStorageMounted)));
  vm.method(platform, "getInternalStorageDir", "", text(std::string(kInternalFiles)));
  vm.method(platform, "getPackageName", "", text(std::string(kPackage)));
  vm.method(platform, "getStarlightEnvironment", "", text("prod"));
  vm.method(platform, "getScreenRotation", "", answer(Value::of(kRotation90)));
  vm.method(platform, "IsInForeground", "", answer(Value::of(1)));
  vm.method(platform, "getSystemMediaVolume", "", answer(Value::ofFloat(1.0F)));
  vm.method(platform, "getAppInstallTime", "", answer(Value::of(kInstallTimeMs)));
  vm.method(platform, "isTablet", "", answer(Value::of(0)));

  vm.method(activity, "getApiLevel", "", answer(Value::of(kApiLevel)));
  vm.method(activity, "getScreenOrientation", "", answer(Value::of(kLandscape)));
  vm.method(activity, "getScreenRotation", "", answer(Value::of(kRotation90)));

  // services left out on purpose answer as on a phone where they are switched off
  for (const char* name : {"setCrashlyticsString", "setCrashlyticsInt", "OnLegalOptOutChanged"}) {
    vm.method(platform, name, "", nothing());
  }
  vm.method("com/firemonkeys/cloudcellapi/util/GetInfo", "GetIsTablet", "", answer(Value::of(0)));
  vm.method("com/firemint/realracing/GoogleNativeAdManager", "Initialise", "", nothing());
  vm.method("com/firemint/realracing/GoogleNativeAdManager", "loadAd", "", nothing());
  vm.method(std::string(kInput), "isAccelerometerAvailable", "", answer(Value::of(0)));
  vm.method(std::string(kInput), "isGyroscopeAvailable", "", answer(Value::of(0)));
  for (const char* name : {"LoadNotifications", "CancelAllNotifications", "SaveNotifications"}) {
    vm.method(std::string(kNotifications), name, "", nothing());
  }
}

}  // namespace rr3::engine::jni
