// The Java VM and the JNI environment the game's libraries get: their function tables in guest
// memory (the indices of the JNI specification), each entry a runtime thunk.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "engine/jni/Java.h"
#include "engine/runtime/Runtime.h"
#include "platform/Memory.h"

namespace rr3::engine::jni {

class Jni {
 public:
  // debug: every Java call the game makes, in the log
  void traceJava(bool on) { traceJava_ = on; }
  Jni(Runtime& runtime, platform::Memory& memory, Vm& vm);
  ~Jni();
  Jni(const Jni&) = delete;
  Jni& operator=(const Jni&) = delete;

  std::uint64_t javaVm() const { return javaVm_; }  // JavaVM*
  std::uint64_t env() const { return env_; }        // JNIEnv*

  // A native method of the game's libraries: registered with RegisterNatives, or exported as
  // Java_<class>_<name>, which the exports function finds.
  void exports(std::function<std::uintptr_t(const std::string& symbol)> find) {
    exports_ = std::move(find);
  }
  std::optional<std::uintptr_t> native(const std::string& className, const std::string& name) const;

  // the static field a class answers before the game sets it
  void staticField(const std::string& className, const std::string& name, Value value);

  static constexpr std::uint32_t kVersion = 0x00010006;  // JNI_VERSION_1_6

 private:
  bool traceJava_ = false;
  struct MethodId {
    std::string className;
    std::string name;
    std::string signature;
    bool isStatic;
  };
  struct FieldId {
    std::string className;
    std::string name;
    std::string signature;
    bool isStatic;
  };

  void install();
  void entry(std::size_t index, const std::string& name, HostFunction function);
  Value invoke(const MethodId& method, Handle self, const std::vector<Value>& arguments);
  std::uint64_t methodId(MethodId method);
  std::uint64_t fieldId(FieldId field);

  Runtime& runtime_;
  platform::Memory& memory_;
  Vm& vm_;
  std::uintptr_t block_ = 0;  // the tables and the two pointers
  std::uint64_t env_ = 0;
  std::uint64_t javaVm_ = 0;
  mutable std::mutex lock_;
  std::map<std::uint64_t, MethodId> methods_;
  std::map<std::string, std::uint64_t> methodIds_;
  std::map<std::uint64_t, FieldId> fields_;
  std::map<std::string, std::uint64_t> fieldIds_;
  std::map<std::string, std::uintptr_t> natives_;
  std::function<std::uintptr_t(const std::string&)> exports_;
  std::uint64_t nextId_ = 0x1000;
};

}  // namespace rr3::engine::jni
