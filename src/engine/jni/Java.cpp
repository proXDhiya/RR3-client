#include "engine/jni/Java.h"

#include <algorithm>
#include <bit>

namespace rr3::engine::jni {

Value Value::ofFloat(float v) { return {std::bit_cast<std::uint32_t>(v)}; }
Value Value::ofDouble(double v) { return {std::bit_cast<std::uint64_t>(v)}; }
float Value::asFloat() const { return std::bit_cast<float>(static_cast<std::uint32_t>(bits)); }
double Value::asDouble() const { return std::bit_cast<double>(bits); }

std::size_t PrimitiveArray::length() const {
  std::size_t size = type == 'J' || type == 'D'   ? 8
                     : type == 'I' || type == 'F' ? 4
                     : type == 'C' || type == 'S' ? 2
                                                  : 1;
  return bytes.size() / size;
}

void Vm::method(const std::string& className, const std::string& name, const std::string& signature,
                Method body) {
  std::lock_guard guard(lock_);
  methods_[className + "." + name + (signature.empty() ? "" : " " + signature)] = std::move(body);
}

void Vm::superclass(const std::string& className, const std::string& super) {
  std::lock_guard guard(lock_);
  supers_[className] = super;
}

Handle Vm::classHandle(const std::string& name) {
  std::lock_guard guard(lock_);
  auto found = classes_.find(name);
  if (found != classes_.end()) {
    return found->second;
  }
  Object cls{"java/lang/Class", {}, {}};
  auto handle = next_;
  next_ += 16;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  objects_[handle] = std::make_unique<Object>(std::move(cls));
  classes_[name] = handle;
  classNames_[handle] = name;
  return handle;
}

std::optional<std::string> Vm::className(Handle clazz) const {
  std::lock_guard guard(lock_);
  auto found = classNames_.find(clazz);
  if (found == classNames_.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::string Vm::classOf(Handle object) const {
  std::lock_guard guard(lock_);
  auto found = objects_.find(object);
  return found == objects_.end() ? "java/lang/Object" : found->second->className;
}

std::vector<std::string> Vm::chain(const std::string& className) const {
  std::vector<std::string> out{className};
  for (auto at = supers_.find(className); at != supers_.end(); at = supers_.find(at->second)) {
    out.push_back(at->second);
    if (out.size() > 32) break;  // NOLINT(cppcoreguidelines-avoid-magic-numbers): a loop of supers
  }
  if (out.back() != "java/lang/Object") {
    out.emplace_back("java/lang/Object");
  }
  return out;
}

bool Vm::isInstance(Handle object, const std::string& className) const {
  std::lock_guard guard(lock_);
  auto classes = chain(classOf(object));
  return std::find(classes.begin(), classes.end(), className) != classes.end();
}

Handle Vm::make(Object object) {
  std::lock_guard guard(lock_);
  auto handle = next_;
  next_ += 16;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  objects_[handle] = std::make_unique<Object>(std::move(object));
  return handle;
}

Handle Vm::string(const std::string& utf8) { return make({"java/lang/String", utf8, {}}); }

std::optional<std::string> Vm::text(Handle string) const {
  std::lock_guard guard(lock_);
  auto found = objects_.find(string);
  if (found == objects_.end()) {
    return std::nullopt;
  }
  const auto* utf8 = std::get_if<std::string>(&found->second->data);
  return utf8 == nullptr ? std::nullopt : std::optional(*utf8);
}

Object* Vm::object(Handle handle) {
  std::lock_guard guard(lock_);
  auto found = objects_.find(handle);
  return found == objects_.end() ? nullptr : found->second.get();
}

const Method* Vm::find(const std::string& className, const std::string& name,
                       const std::string& signature) const {
  std::lock_guard guard(lock_);
  for (const auto& cls : chain(className)) {
    std::string key = cls;
    key.append(".").append(name);
    auto any = methods_.find(key);
    key.append(" ").append(signature);
    auto exact = methods_.find(key);
    if (exact != methods_.end()) {
      return &exact->second;
    }
    if (any != methods_.end()) {
      return &any->second;
    }
  }
  return nullptr;
}

void Vm::unknown(const std::string& className, const std::string& name,
                 const std::string& signature) {
  auto key = className + "." + name + signature;
  {
    std::lock_guard guard(lock_);
    if (!reported_.insert(key).second) {
      return;
    }
  }
  log_("Java method not provided yet: " + key);
}

Signature Signature::parse(const std::string& text) {
  Signature out;
  std::size_t i = text.find('(');
  if (i == std::string::npos) {
    return out;
  }
  ++i;
  while (i < text.size() && text[i] != ')') {
    std::size_t start = i;
    while (i < text.size() && text[i] == '[') ++i;
    if (i < text.size() && text[i] == 'L') {
      i = text.find(';', i);
      if (i == std::string::npos) return out;
    }
    ++i;
    out.parameters.push_back(text.substr(start, i - start));
  }
  out.result = i + 1 < text.size() ? text.substr(i + 1) : "V";
  return out;
}

}  // namespace rr3::engine::jni

namespace rr3::engine::jni {

Value Vm::callJava(Handle self, const std::string& name, std::span<const Value> arguments) {
  const auto* method = find(classOf(self), name, "");
  return method == nullptr ? Value{} : (*method)(*this, self, arguments);
}

void Vm::setStatic(const std::string& className, const std::string& name, Value value) {
  std::lock_guard guard(lock_);
  statics_[className + "." + name] = value;
}

Value Vm::getStatic(const std::string& className, const std::string& name) const {
  std::lock_guard guard(lock_);
  auto found = statics_.find(className + "." + name);
  return found == statics_.end() ? Value{} : found->second;
}

void Vm::natives(NativeCall call) {
  std::lock_guard guard(lock_);
  natives_ = std::move(call);
}

std::string Vm::callNative(const std::string& className, const std::string& name, Handle self,
                           std::vector<std::uint64_t> integers) {
  NativeCall call;
  {
    std::lock_guard guard(lock_);
    call = natives_;
  }
  if (!call) return "no game to call " + className + "." + name;
  auto stopped = call(className, name, self, std::move(integers));
  if (!stopped.empty()) log("native " + className + "." + name + " stopped: " + stopped);
  return stopped;
}

void Vm::post(std::function<void()> work) {
  std::lock_guard guard(queueLock_);
  queue_.push_back(std::move(work));
}

void Vm::postAfter(std::chrono::milliseconds delay, std::function<void()> work) {
  std::lock_guard guard(queueLock_);
  timed_.emplace(std::chrono::steady_clock::now() + delay, std::move(work));
}

std::size_t Vm::runQueue(std::chrono::microseconds budget) {
  auto now = std::chrono::steady_clock::now();
  auto deadline = now + budget;
  {
    std::lock_guard guard(queueLock_);
    while (!timed_.empty() && timed_.begin()->first <= now) {
      queue_.push_back(std::move(timed_.begin()->second));
      timed_.erase(timed_.begin());
    }
  }
  std::size_t ran = 0;
  for (;;) {
    std::function<void()> work;
    {
      std::lock_guard guard(queueLock_);
      if (queue_.empty()) break;
      work = std::move(queue_.front());
      queue_.pop_front();
    }
    work();
    ++ran;
    if (std::chrono::steady_clock::now() >= deadline) break;
  }
  return ran;
}

std::size_t Vm::queued() const {
  std::lock_guard guard(queueLock_);
  return queue_.size();
}

void Vm::asker(Ask ask) {
  std::lock_guard guard(lock_);
  ask_ = std::move(ask);
}

int Vm::ask(const std::string& title, const std::string& text,
            const std::vector<std::string>& buttons) {
  Ask ask;
  {
    std::lock_guard guard(lock_);
    ask = ask_;
  }
  return ask ? ask(title, text, buttons) : -1;
}

void Vm::screen(int width, int height) {
  std::lock_guard guard(lock_);
  screen_ = {width, height};
}

std::pair<int, int> Vm::screen() const {
  std::lock_guard guard(lock_);
  return screen_;
}

}  // namespace rr3::engine::jni
