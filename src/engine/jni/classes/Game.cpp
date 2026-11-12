// The game's own Java classes: the activity and the helpers its native code asks about the phone.
// The answers describe an Android 13 phone with the app installed in its usual places, which the
// engine's Android paths serve from the player's game folder and profile.
#include <atomic>
#include <cctype>
#include <mutex>
#include <string_view>
#include <utility>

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
constexpr std::int64_t kMemoryMb = 4096;
constexpr std::int64_t kCpuCount = 4;
constexpr std::int64_t kCpuSpeedKhz = 2'000'000;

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

std::atomic<bool>& exitRequested() {
  static std::atomic<bool> requested{false};
  return requested;
}

bool takeExitRequest() { return exitRequested().exchange(false); }

namespace {

struct TextField {
  std::int64_t field = 0;
  std::int64_t maxLength = 0;
  bool upper = false;
  bool lettersAndDigits = false;
  std::string first;
  std::string text;
};

struct TextFields {
  std::mutex lock;
  std::optional<TextField> open;
  std::optional<bool> inputChange;
};

TextFields& textFields() {
  static TextFields fields;
  return fields;
}

// what of the typed text the field takes: upper case, letters and digits, printable, its length
std::string accepted(const TextField& field, const std::string& typed) {
  std::string out;
  for (unsigned char c : typed) {
    if (c == '\r' || c == '\n' || c == '\t' || (c < 0x80 && std::isprint(c) == 0)) continue;
    if (field.lettersAndDigits && c < 0x80 && std::isalnum(c) == 0 && c != ' ') continue;
    out.push_back(field.upper && c < 0x80 ? static_cast<char>(std::toupper(c)) : static_cast<char>(c));
  }
  if (field.maxLength > 0) {
    auto room = field.maxLength - static_cast<std::int64_t>(field.text.size());
    out.resize(static_cast<std::size_t>(std::max<std::int64_t>(0, std::min<std::int64_t>(room, out.size()))));
  }
  return out;
}

}  // namespace

bool textFieldOpen() {
  std::lock_guard guard(textFields().lock);
  return textFields().open.has_value();
}

std::optional<TextFieldChange> editTextField(TextEdit edit, const std::string& typed) {
  auto& fields = textFields();
  std::lock_guard guard(fields.lock);
  if (!fields.open) return std::nullopt;
  auto& field = *fields.open;
  switch (edit) {
    case TextEdit::Type: {
      auto add = accepted(field, typed);
      if (add.empty()) return std::nullopt;
      field.text += add;
      break;
    }
    case TextEdit::Erase:
      if (field.text.empty()) return std::nullopt;
      // one character: the last UTF-8 sequence
      do {
        field.text.pop_back();
      } while (!field.text.empty() && (static_cast<unsigned char>(field.text.back()) & 0xC0) == 0x80);
      break;
    case TextEdit::Cancel:
      field.text = field.first;
      [[fallthrough]];
    case TextEdit::Done: {
      TextFieldChange change{field.text, field.field, true};
      fields.open.reset();
      fields.inputChange = false;
      return change;
    }
  }
  return TextFieldChange{field.text, field.field, false};
}

std::optional<bool> takeTextInputChange() {
  std::lock_guard guard(textFields().lock);
  return std::exchange(textFields().inputChange, std::nullopt);
}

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
  vm.method(platform, "getTotalMemory", "", answer(Value::of(kMemoryMb)));
  // the app's memory in bytes, as the reference: 512 MiB in use, 2 GiB free
  constexpr std::int64_t kAppUsed = std::int64_t{512} << 20U;
  constexpr std::int64_t kAppFree = std::int64_t{2} << 30U;
  vm.method(platform, "getAppMemoryUsage", "", answer(Value::of(kAppUsed)));
  vm.method(platform, "getAppMemoryFree", "", answer(Value::of(kAppFree)));
  vm.method(platform, "GetDeviceHardware", "", text("desktop"));
  vm.method(platform, "getLocale", "", text("en_US"));
  vm.method(platform, "getCountry", "", text("US"));
  vm.method(platform, "getCarrierName", "",
            text("google"));  // the store of this build: Google Play
  vm.method(platform, "getCarrier", "", text(""));
  vm.method(platform, "getStringExtra", "", nothing());
  vm.method(platform, "toggleIdleMode", "", nothing());
  vm.method(platform, "dismissMessage", "", nothing());
  vm.method(platform, "getScreenWidth", "",
            [](Vm& vm, Handle, std::span<const Value>) { return Value::of(vm.screen().first); });
  vm.method(platform, "getScreenHeight", "",
            [](Vm& vm, Handle, std::span<const Value>) { return Value::of(vm.screen().second); });
  vm.method(platform, "getCloudcellEnvironment", "", text("live"));  // res/values: cc_server_env
  vm.method(platform, "getBuildDevice", "", text("desktop"));
  vm.method(platform, "getBuildManufacturer", "", text("rr3-client"));
  vm.method(platform, "getScreenDensityName", "", text("xhdpi"));
  vm.method(platform, "getScreenSizeName", "", text("large"));
  vm.method(platform, "getSupportedAbis", "", text("arm64-v8a"));
  vm.method(platform, "getCpuCount", "", answer(Value::of(kCpuCount)));
  vm.method(platform, "getCpuSpeed", "", answer(Value::of(kCpuSpeedKhz)));
  vm.method(platform, "getCpuName", "", text("ARMv8"));
  // the network: an unmetered Wi-Fi connection (bits: carrier 1, Wi-Fi 2, ethernet 4, unmetered 8)
  vm.method(platform, "isNetworkAvailable", "", [](Vm&, Handle, std::span<const Value> a) {
    constexpr std::int64_t kWifiEthernetUnmetered = 2 | 4 | 8;
    return Value::of(!a.empty() && (a[0].asLong() & kWifiEthernetUnmetered) != 0 ? 1 : 0);
  });
  vm.method(platform, "isMobileDataAvailable", "", answer(Value::of(0)));
  vm.method(platform, "getMobileDataType", "", text(""));
  vm.method(platform, "isWifiAvailable", "", answer(Value::of(1)));
  vm.method(platform, "openNetworkSettings", "", nothing());
  vm.method(platform, "isNetworkSettingsShown", "", answer(Value::of(0)));
  // the game's dialog, shown between frames as a desktop message box; the chosen button's callback
  // id goes back to the game as GLView.queueEvent(MessageExecuteCallback) does
  vm.method(platform, "showMessage", "", [](Vm& vm, Handle, std::span<const Value> a) {
    auto textOf = [&vm](Value v) { return vm.text(v.bits).value_or(""); };
    auto title = a.empty() ? std::string() : textOf(a[0]);
    auto body = a.size() < 2 ? std::string() : textOf(a[1]);
    std::vector<std::pair<std::string, std::int64_t>> buttons;
    for (std::size_t i = 2; i < 5 && i + 3 < a.size(); ++i) {
      auto label = textOf(a[i]);
      if (!label.empty()) buttons.emplace_back(label, a[i + 3].asLong());
    }
    if (buttons.empty()) buttons.emplace_back("OK", 0);
    vm.log("game dialog: " + title + " - " + body);
    vm.post([&vm, title, body, buttons] {
      std::vector<std::string> labels;
      for (const auto& b : buttons) labels.push_back(b.first);
      auto hit = vm.ask(title, body, labels);
      auto id = hit >= 0 && static_cast<std::size_t>(hit) < buttons.size()
                    ? buttons[static_cast<std::size_t>(hit)].second
                    : 0;
      vm.log("dialog '" + title +
             "': " + (hit >= 0 ? labels[static_cast<std::size_t>(hit)] : std::string("closed")));
      if (id != 0) {
        vm.callNative(std::string(kActivity), "alertMessageExecuteCallback",
                      vm.getStatic(std::string(kActivity), "instance").bits,
                      {static_cast<std::uint64_t>(id)});
      }
    });
    return Value{};
  });
  vm.method(activity, "getClassLoader", "", [](Vm& vm, Handle, std::span<const Value>) {
    return Value::handle(vm.make({"java/lang/ClassLoader", {}, {}}));
  });
  // Firebase remote config without a fetch: a FirebaseRemoteConfig's defaults (the server's values come
  // with the bridge)
  vm.method(platform, "GetStringValueFromRemoteConfig", "", text(""));
  vm.method(platform, "GetFloatValueFromRemoteConfig", "", answer(Value::ofFloat(0.0F)));
  vm.method(platform, "GetBooleanValueFromRemoteConfig", "", answer(Value::of(0)));
  // notifications are allowed: a PC has nothing to ask (the game asked at every start otherwise)
  vm.method(platform, "isNotificationPermissionGranted", "", answer(Value::of(1)));
  // Google's native ads: none
  for (const char* name : {"<init>", "Initialise", "loadAd", "SetAdLanguageId"}) {
    vm.method("com/firemint/realracing/GoogleNativeAdManager", name, "", nothing());
  }
  // the game's own Exit: the client closes as when the window is closed
  vm.method(platform, "exitApp", "", [](Vm& vm, Handle, std::span<const Value>) {
    vm.log("the game asks to exit");
    exitRequested() = true;
    return Value{};
  });
  // the game's text fields: showKeyboardInput(field, maxLength, upper, lettersAndDigits, flag, text)
  vm.method(activity, "showKeyboardInput", "", [](Vm& vm, Handle, std::span<const Value> a) {
    TextField field;
    if (a.size() >= 6) {
      field.field = a[0].asLong();
      field.maxLength = a[1].asLong();
      field.upper = a[2].asLong() != 0;
      field.lettersAndDigits = a[3].asLong() != 0;
      field.first = field.text = vm.text(a[5].bits).value_or("");
    }
    vm.log("text field open (up to " + std::to_string(field.maxLength) + " characters)");
    std::lock_guard guard(textFields().lock);
    textFields().open = field;
    textFields().inputChange = true;
    return Value{};
  });
  vm.method(activity, "hideKeyboardInput", "", [](Vm&, Handle, std::span<const Value>) {
    std::lock_guard guard(textFields().lock);
    textFields().open.reset();
    textFields().inputChange = false;
    return Value{};
  });
  vm.method(activity, "isKeyboardInputShown", "",
            [](Vm&, Handle, std::span<const Value>) { return Value::of(textFieldOpen() ? 1 : 0); });
  // "Update" buttons: there is no store
  vm.method(platform, "RedirectToPlayStore", "", nothing());
  // ARCore: UNSUPPORTED_DEVICE_NOT_CAPABLE, a final answer (the unknown ones make the game ask again)
  constexpr std::int64_t kArNotCapable = 100;
  vm.method("com/google/ar/core/ArCoreApkJniAdapter", "checkAvailability", "",
            answer(Value::of(kArNotCapable)));
  for (const char* name : {"createControllerManager", "hideSplash", "setSkipOnDestroyJNI"}) {
    vm.method(activity, name, "", nothing());
  }
  for (const char* name :
       {"HasDisplayCutout", "ShouldUseDefaultDisplayCutout", "areHeadphonesConnected"}) {
    vm.method(activity, name, "", answer(Value::of(0)));
  }
  vm.method("com/firemint/realracing/AudioStreamManager", "staticIsUserMusicPlaying", "",
            answer(Value::of(0)));
  vm.method(std::string(kInput), "enableAccelerometer", "", nothing());
  vm.method(std::string(kInput), "enableGyroscope", "", nothing());
  vm.method("com/firemint/realracing/GoogleNativeAdManager", "SetAdLanguageId", "", nothing());
  vm.method(std::string(kInput), "isAccelerometerAvailable", "", answer(Value::of(0)));
  vm.method(std::string(kInput), "isGyroscopeAvailable", "", answer(Value::of(0)));
  for (const char* name : {"LoadNotifications", "CancelAllNotifications", "SaveNotifications",
                           "CancelNotification", "showNotification"}) {
    vm.method(std::string(kNotifications), name, "", nothing());
  }
}

}  // namespace rr3::engine::jni
