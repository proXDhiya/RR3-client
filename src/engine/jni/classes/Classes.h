// The Java classes the game calls, implemented on the host, one install function per area.
#pragma once

#include "engine/jni/Java.h"

namespace rr3::engine::jni {

void installLanguage(Vm& vm);  // java.lang: Object, Class, ClassLoader, String, Thread, System

}  // namespace rr3::engine::jni
