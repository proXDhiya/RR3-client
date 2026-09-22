// The Java side of the game, as far as the engine plays it: objects, classes, and the Java
// methods the game calls, implemented on the host. The game sees an object as an opaque handle.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace rr3::engine::jni {

// jobject, jclass, jstring...: 0 is null
using Handle = std::uint64_t;

// one argument or result: a handle, an integer of any size, a float or a double, by its JNI type
struct Value {
  std::uint64_t bits = 0;
  static Value of(std::int64_t v) { return {static_cast<std::uint64_t>(v)}; }
  static Value handle(Handle h) { return {h}; }
  static Value ofFloat(float v);
  static Value ofDouble(double v);
  std::int32_t asInt() const { return static_cast<std::int32_t>(bits); }
  std::int64_t asLong() const { return static_cast<std::int64_t>(bits); }
  float asFloat() const;
  double asDouble() const;
};

struct PrimitiveArray {
  char type;  // Z B C S I J F D
  std::vector<std::uint8_t> bytes;
  std::size_t length() const;
};

struct DirectBuffer {
  std::uint64_t address;
  std::int64_t capacity;
};

struct Object {
  std::string className;  // java/lang/String
  std::variant<std::monostate, std::string, PrimitiveArray, std::vector<Handle>, DirectBuffer> data;
  std::map<std::string, Value> fields;
};

class Vm;

// A Java method on the host: the object it runs on (0 for a static method) and its arguments.
using Method = std::function<Value(Vm& vm, Handle self, std::span<const Value> arguments)>;

// What the game sees of Java: classes by name, their methods, and the objects made so far.
class Vm {
 public:
  using Log = std::function<void(const std::string&)>;
  explicit Vm(Log log) : log_(std::move(log)) {}

  // a method implemented on the host: by class, name and signature ("" for any signature)
  void method(const std::string& className, const std::string& name, const std::string& signature,
              Method body);
  void superclass(const std::string& className, const std::string& super);

  Handle classHandle(const std::string& name);
  std::string classOf(Handle object) const;  // java/lang/Object for an unknown handle
  std::optional<std::string> className(Handle clazz) const;  // when the handle is a class
  bool isInstance(Handle object, const std::string& className) const;

  Handle make(Object object);
  Handle string(const std::string& utf8);
  std::optional<std::string> text(Handle string) const;
  Object* object(Handle handle);

  // the host method for this call, searched in the class, then its superclasses
  const Method* find(const std::string& className, const std::string& name,
                     const std::string& signature) const;
  // a Java call nobody implemented: logged once, answered with the type's default
  void unknown(const std::string& className, const std::string& name, const std::string& signature);

  void log(const std::string& text) { log_(text); }

 private:
  std::vector<std::string> chain(const std::string& className) const;

  Log log_;
  mutable std::recursive_mutex lock_;
  std::map<std::string, Method> methods_;  // "class.name signature" and "class.name"
  std::map<std::string, std::string> supers_;
  std::map<std::string, Handle> classes_;
  std::map<Handle, std::string> classNames_;
  std::map<Handle, std::unique_ptr<Object>> objects_;
  std::set<std::string> reported_;
  Handle next_ = 0x10;  // handles step by 16: never 0, aligned like pointers
};

// The parameter types and the return type of a JNI signature: "(ILjava/lang/String;[F)Z".
struct Signature {
  std::vector<std::string> parameters;  // "I", "Ljava/lang/String;", "[F"
  std::string result;                   // "Z"
  static Signature parse(const std::string& text);
};

}  // namespace rr3::engine::jni
