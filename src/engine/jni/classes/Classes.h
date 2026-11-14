// The Java classes the game calls, implemented on the host, one install function per area.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/jni/Java.h"

namespace rr3::engine::jni {

void installLanguage(Vm& vm);  // java.lang: Object, Class, ClassLoader, String, Thread, System

// What the game's own Java classes answer about the phone and the app.
struct Device {
  std::string uid;         // a random id kept in the profile, never the player's real device's
  std::string appVersion;  // the APK's versionName
};

// com.firemint.realracing: MainActivity, Platform, Input, LocalNotificationsCenter
void installGame(Vm& vm, const Device& device);
// whether the game asked to close (its own Exit: Escape, then Exit the game); asking clears it
bool takeExitRequest();

// The game's text field (team names, search, the team wall): MainActivity.showKeyboardInput opens
// one, the PC keyboard types into it. An edit gives the text to send back to the game with
// onKeyboardInputUpdate, or with onKeyboardInputDone when the field is done.
enum class TextEdit : std::uint8_t { Type, Erase, Done, Cancel };
struct TextFieldChange {
  std::string text;
  std::int64_t field = 0;
  bool done = false;
};
bool textFieldOpen();
std::optional<TextFieldChange> editTextField(TextEdit edit, const std::string& typed = {});
// whether the window's text input must start (true) or stop (false) since the last ask
std::optional<bool> takeTextInputChange();

// java.util maps, lists, sets, iterators, Date and the boxed numbers
void installCollections(Vm& vm);
Handle makeMap(Vm& vm, const std::vector<std::pair<std::string, std::string>>& values);
Handle makeList(Vm& vm, std::vector<Handle> values);
bool sameKey(Vm& vm, Handle a, Handle b);  // strings by text, boxes by value, others by identity

// What the SDKs inside the game are told.
struct Services {
  std::string deviceUid;
  std::string appVersion;
  std::filesystem::path sharedPreferences;  // host folder of the app's shared preferences
  bool rewardedVideos = false;              // the server's setting: videos granted at once
  // a file of the APK's assets folder, as text; none when the APK has no such file
  std::function<std::optional<std::string>(const std::string& name)> apkAsset;
  std::string birthMonth = "1990-01";  // the age gate's answer (YYYY-MM): an adult
};

// Glu: central services platform, ads, analytics and customer support switched off
void installGlu(Vm& vm, const Services& services);
// EA Nimble: components, the offline startup, environment, persistence, MTX empty, no push
void installNimble(Vm& vm, const Services& services);

// An answer of the server bridge to one of the game's HTTP requests.
struct HttpResponse {
  std::int64_t status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
  std::vector<std::uint8_t> body;
};

// What CloudCell's Java side reaches outside the Java model.
struct CloudCellServices {
  std::string deviceUid;
  // the career's driver: with a name the game sees a signed-in player of that name instead of
  // "Guest"; with a picture too (PNG) it shows it as the player's avatar. Nothing leaves the PC.
  std::string driverName;
  std::string driverId;
  std::vector<std::uint8_t> driverPicture;
  // the server bridge: none when it cannot answer (the host is then unreachable for the game)
  std::function<std::optional<HttpResponse>(const std::string& method, const std::string& url,
                                            const std::vector<std::pair<std::string, std::string>>& headers,
                                            const std::vector<std::uint8_t>& body)>
      http;
};

// com.firemonkeys.cloudcellapi: HttpRequest to the bridge, GetInfo, the signed-out social workers
void installCloudCell(Vm& vm, CloudCellServices services);

// What the text classes reach outside the Java model.
struct TextServices {
  // the host file of an Android path, none when it does not exist
  std::function<std::optional<std::filesystem::path>(const std::string&)> file;
  // a GL function of the game's context, null before the window exists
  std::function<void*(const std::string&)> glFunction;
};

// Font and GlyphVector: Android's text on FreeType, textures in the game's GL context
void installText(Vm& vm, TextServices services);

}  // namespace rr3::engine::jni
