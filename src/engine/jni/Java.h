// The Java side of the game, as far as the engine plays it: objects, classes, and the Java
// methods the game calls, implemented on the host. The game sees an object as an opaque handle.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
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
  // a string, a primitive array, an object array (also the items of a list, a set or an iterator),
  // a direct buffer, or the entries of a map
  std::variant<std::monostate, std::string, PrimitiveArray, std::vector<Handle>, DirectBuffer,
               std::vector<std::pair<Handle, Handle>>>
      data;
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
  // a host method run from the host, on an object, by name (any signature); the default when none
  Value callJava(Handle self, const std::string& name, std::span<const Value> arguments);
  // a Java call nobody implemented: logged once, answered with the type's default
  void unknown(const std::string& className, const std::string& name, const std::string& signature);

  void log(const std::string& text) { log_(text); }

  // static fields of the Java classes
  void setStatic(const std::string& className, const std::string& name, Value value);
  Value getStatic(const std::string& className, const std::string& name) const;

  // A native method of the game called from Java (a callback, a broadcast, a component step), with
  // its integer arguments: empty when it returned, else why it stopped.
  using NativeCall =
      std::function<std::string(const std::string& className, const std::string& name, Handle self,
                                std::vector<std::uint64_t> integers)>;
  void natives(NativeCall call);
  std::string callNative(const std::string& className, const std::string& name, Handle self,
                         std::vector<std::uint64_t> integers);

  // Work Java does on the app's UI thread: queued from any thread, run by the frame loop between
  // frames for at most `budget`. Returns how many ran.
  void post(std::function<void()> work);
  // work for the UI thread once the delay has passed
  void postAfter(std::chrono::milliseconds delay, std::function<void()> work);
  std::size_t runQueue(std::chrono::microseconds budget);
  std::size_t queued() const;

  // The game's dialog shown to the player: the button chosen (index), or -1. Without a window: -1.
  using Ask = std::function<int(const std::string& title, const std::string& text,
                                const std::vector<std::string>& buttons)>;
  void asker(Ask ask);
  int ask(const std::string& title, const std::string& text,
          const std::vector<std::string>& buttons);

  // the view's size in pixels
  void screen(int width, int height);
  std::pair<int, int> screen() const;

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
  std::map<std::string, Value> statics_;
  NativeCall natives_;
  Ask ask_;
  mutable std::mutex queueLock_;
  std::deque<std::function<void()>> queue_;
  std::multimap<std::chrono::steady_clock::time_point, std::function<void()>> timed_;
  std::pair<int, int> screen_{0, 0};
  Handle next_ = 0x10;  // handles step by 16: never 0, aligned like pointers
};

// The parameter types and the return type of a JNI signature: "(ILjava/lang/String;[F)Z".
struct Signature {
  std::vector<std::string> parameters;  // "I", "Ljava/lang/String;", "[F"
  std::string result;                   // "Z"
  static Signature parse(const std::string& text);
};

}  // namespace rr3::engine::jni
