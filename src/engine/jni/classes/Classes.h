// The Java classes the game calls, implemented on the host, one install function per area.
#pragma once

#include <string>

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

}  // namespace rr3::engine::jni
