// java.lang as the game uses it.
#include <algorithm>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

// "com.ea.nimble.Base" -> "com/ea/nimble/Base"
std::string internalName(std::string name) {
  std::replace(name.begin(), name.end(), '.', '/');
  return name;
}

}  // namespace

void installLanguage(Vm& vm) {
  vm.method("java/lang/Class", "getClassLoader", "", [](Vm& v, Handle, std::span<const Value>) {
    return Value::handle(v.make({"java/lang/ClassLoader", {}, {}}));
  });
  vm.method("java/lang/ClassLoader", "loadClass", "", [](Vm& v, Handle, std::span<const Value> a) {
    auto name = v.text(a[0].bits);
    return Value::handle(name ? v.classHandle(internalName(*name)) : 0);
  });
  vm.method("java/lang/Class", "getName", "", [](Vm& v, Handle self, std::span<const Value>) {
    auto name = v.className(self).value_or("java/lang/Object");
    std::replace(name.begin(), name.end(), '/', '.');
    return Value::handle(v.string(name));
  });
  vm.method("java/lang/Object", "getClass", "", [](Vm& v, Handle self, std::span<const Value>) {
    return Value::handle(v.classHandle(v.classOf(self)));
  });
  vm.method("java/lang/Object", "hashCode", "", [](Vm&, Handle self, std::span<const Value>) {
    return Value::of(static_cast<std::int64_t>(self >> 4U));
  });
  vm.method("java/lang/Object", "equals", "", [](Vm&, Handle self, std::span<const Value> a) {
    return Value::of(self == a[0].bits ? 1 : 0);
  });
  vm.method("java/lang/String", "length", "", [](Vm& v, Handle self, std::span<const Value>) {
    return Value::of(static_cast<std::int64_t>(v.text(self).value_or("").size()));
  });
  vm.method("java/lang/String", "equals", "", [](Vm& v, Handle self, std::span<const Value> a) {
    return Value::of(v.text(self) == v.text(a[0].bits) ? 1 : 0);
  });
  vm.method("java/lang/Enum", "ordinal", "", [](Vm& v, Handle self, std::span<const Value>) {
    auto* o = v.object(self);
    auto found = o == nullptr ? decltype(o->fields)::iterator{} : o->fields.find("ordinal");
    return o != nullptr && found != o->fields.end() ? found->second : Value::of(0);
  });
  vm.method("java/lang/Object", "toString", "", [](Vm& v, Handle self, std::span<const Value>) {
    auto text = v.text(self);
    return Value::handle(v.string(text ? *text : v.classOf(self)));
  });
}

}  // namespace rr3::engine::jni
