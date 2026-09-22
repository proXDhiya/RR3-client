#include "engine/jni/Jni.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

#include "engine/runtime/libc/Format.h"

namespace rr3::engine::jni {
namespace {

// the JNIEnv and JavaVM tables (jni.h of the JNI specification)
constexpr std::size_t kEnvEntries = 234;
constexpr std::size_t kVmEntries = 8;
constexpr std::size_t kBlock = (kEnvEntries + kVmEntries + 2) * 8;
constexpr std::array<const char*, 10> kTypes = {"Object", "Boolean", "Byte",  "Char",   "Short",
                                                "Int",    "Long",    "Float", "Double", "Void"};
constexpr std::array<char, 10> kTypeCodes = {'L', 'Z', 'B', 'C', 'S', 'I', 'J', 'F', 'D', 'V'};
constexpr std::array<char, 8> kPrimitives = {'Z', 'B', 'C', 'S', 'I', 'J', 'F', 'D'};
constexpr std::array<const char*, 8> kPrimitiveNames = {"Boolean", "Byte", "Char",  "Short",
                                                        "Int",     "Long", "Float", "Double"};
constexpr std::size_t kCall = 34;
constexpr std::size_t kCallNonvirtual = 64;
constexpr std::size_t kCallStatic = 114;
constexpr std::size_t kGetField = 95;
constexpr std::size_t kSetField = 104;
constexpr std::size_t kGetStaticField = 145;
constexpr std::size_t kSetStaticField = 154;
constexpr std::size_t kNewArray = 175;
constexpr std::size_t kGetElements = 183;
constexpr std::size_t kReleaseElements = 191;
constexpr std::size_t kGetRegion = 199;
constexpr std::size_t kSetRegion = 207;
constexpr std::size_t kNativeMethodSize = 24;  // JNINativeMethod: name, signature, function
constexpr std::uint64_t kOk = 0;
constexpr std::uint64_t kGlobalReference = 2;

std::size_t elementSize(char type) {
  return type == 'J' || type == 'D'   ? 8
         : type == 'I' || type == 'F' ? 4
         : type == 'C' || type == 'S' ? 2
                                      : 1;
}

// the arguments of a call, typed by the signature: floats travel as doubles through "..."
std::vector<Value> read(const Signature& s, libc::Arguments& in) {
  std::vector<Value> out;
  for (const auto& p : s.parameters) {
    if (p == "F")
      out.push_back(Value::ofFloat(static_cast<float>(in.floating())));
    else if (p == "D")
      out.push_back(Value::ofDouble(in.floating()));
    else
      out.push_back(Value{in.integer()});
  }
  return out;
}

std::vector<Value> readArray(const Signature& s, const std::uint64_t* values) {
  std::vector<Value> out;
  for (std::size_t i = 0; i < s.parameters.size(); ++i) {
    out.push_back(Value{s.parameters[i] == "F" ? values[i] & 0xFFFFFFFFU : values[i]});
  }
  return out;
}

void answer(Call& c, char type, Value v) {
  if (type == 'F')
    c.returnsFloat(v.asFloat());
  else if (type == 'D')
    c.returnsDouble(v.asDouble());
  else if (type != 'V')
    c.returns(v.bits);
}

std::u16string utf16(const std::string& utf8) {
  std::u16string out;
  for (std::size_t i = 0; i < utf8.size();) {
    auto c = static_cast<unsigned char>(utf8[i]);
    std::uint32_t point = c;
    std::size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
    if (n > 1) {
      point = c & (0x7F >> n);
      for (std::size_t k = 1; k < n && i + k < utf8.size(); ++k)
        point = (point << 6U) | (utf8[i + k] & 0x3F);
    }
    i += n;
    if (point >= 0x10000) {
      point -= 0x10000;
      out.push_back(static_cast<char16_t>(0xD800 + (point >> 10U)));
      out.push_back(static_cast<char16_t>(0xDC00 + (point & 0x3FFU)));
    } else {
      out.push_back(static_cast<char16_t>(point));
    }
  }
  return out;
}

std::string utf8(const char16_t* text, std::size_t length) {
  std::string out;
  for (std::size_t i = 0; i < length; ++i) {
    std::uint32_t point = text[i];
    if (point >= 0xD800 && point < 0xDC00 && i + 1 < length) {
      point = 0x10000 + ((point - 0xD800) << 10U) + (text[++i] - 0xDC00);
    }
    if (point < 0x80)
      out.push_back(static_cast<char>(point));
    else if (point < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (point >> 6U)));
      out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
    } else if (point < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (point >> 12U)));
      out.push_back(static_cast<char>(0x80 | ((point >> 6U) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (point >> 18U)));
      out.push_back(static_cast<char>(0x80 | ((point >> 12U) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((point >> 6U) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
    }
  }
  return out;
}

// Java_<class>_<name> as javah mangles them
std::string mangle(const std::string& text) {
  std::string out;
  for (char c : text) {
    if (c == '/')
      out += "_";
    else if (c == '_')
      out += "_1";
    else if (c == ';')
      out += "_2";
    else if (c == '[')
      out += "_3";
    else
      out.push_back(c);
  }
  return out;
}

}  // namespace

Jni::Jni(Runtime& runtime, platform::Memory& memory, Vm& vm)
    : runtime_(runtime), memory_(memory), vm_(vm) {
  block_ = memory_.allocate(kBlock);
  auto* words = reinterpret_cast<std::uint64_t*>(block_);  // NOLINT(performance-no-int-to-ptr)
  env_ = block_ + (kEnvEntries + kVmEntries) * 8;
  javaVm_ = env_ + 8;
  words[kEnvEntries + kVmEntries] = block_;                        // *env -> env table
  words[kEnvEntries + kVmEntries + 1] = block_ + kEnvEntries * 8;  // *vm -> vm table
  install();
}

Jni::~Jni() { memory_.release(block_, kBlock); }

void Jni::entry(std::size_t index, const std::string& name, HostFunction function) {
  auto symbol = "JNI." + name;
  runtime_.function(symbol, std::move(function));
  auto* words = reinterpret_cast<std::uint64_t*>(block_);  // NOLINT(performance-no-int-to-ptr)
  words[index] = runtime_.resolve(symbol);
}

std::uint64_t Jni::methodId(MethodId method) {
  std::lock_guard guard(lock_);
  auto key = method.className + "." + method.name + method.signature + (method.isStatic ? "S" : "");
  auto found = methodIds_.find(key);
  if (found != methodIds_.end()) return found->second;
  auto id = nextId_ += 16;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  methods_[id] = std::move(method);
  methodIds_[key] = id;
  return id;
}

std::uint64_t Jni::fieldId(FieldId field) {
  std::lock_guard guard(lock_);
  auto key = field.className + "." + field.name + (field.isStatic ? "S" : "");
  auto found = fieldIds_.find(key);
  if (found != fieldIds_.end()) return found->second;
  auto id = nextId_ += 16;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  fields_[id] = std::move(field);
  fieldIds_[key] = id;
  return id;
}

void Jni::staticField(const std::string& className, const std::string& name, Value value) {
  std::lock_guard guard(lock_);
  statics_[className + "." + name] = value;
}

std::optional<std::uintptr_t> Jni::native(const std::string& className,
                                          const std::string& name) const {
  {
    std::lock_guard guard(lock_);
    auto found = natives_.find(className + "." + name);
    if (found != natives_.end()) return found->second;
  }
  if (exports_) {
    auto address = exports_("Java_" + mangle(className) + "_" + mangle(name));
    if (address != 0) return address;
  }
  return std::nullopt;
}

Value Jni::invoke(const MethodId& method, Handle self, const std::vector<Value>& arguments) {
  auto cls = method.isStatic || self == 0 ? method.className : vm_.classOf(self);
  if (const auto* body = vm_.find(cls, method.name, method.signature)) {
    return (*body)(vm_, self, arguments);
  }
  if (cls != method.className) {
    if (const auto* body = vm_.find(method.className, method.name, method.signature)) {
      return (*body)(vm_, self, arguments);
    }
  }
  vm_.unknown(method.className, method.name, method.signature);
  return {};
}

void Jni::install() {
  auto method = [this](std::uint64_t id) -> std::optional<MethodId> {
    std::lock_guard guard(lock_);
    auto found = methods_.find(id);
    return found == methods_.end() ? std::nullopt : std::optional(found->second);
  };
  auto field = [this](std::uint64_t id) -> std::optional<FieldId> {
    std::lock_guard guard(lock_);
    auto found = fields_.find(id);
    return found == fields_.end() ? std::nullopt : std::optional(found->second);
  };
  auto className = [this](Handle h) { return vm_.className(h).value_or("java/lang/Object"); };

  entry(4, "GetVersion", [](Call& c) { c.returns(std::uint64_t{kVersion}); });
  entry(6, "FindClass", [this](Call& c) { c.returns(vm_.classHandle(c.text(1))); });
  entry(10, "GetSuperclass", [this](Call& c) {
    c.returns(
        vm_.classHandle("java/lang/Object") == c.u64(1) ? 0 : vm_.classHandle("java/lang/Object"));
  });
  entry(11, "IsAssignableFrom", [](Call& c) { c.returns(std::uint64_t{1}); });
  entry(13, "Throw", [this](Call& c) {
    vm_.log("the game threw a Java exception");
    c.returns(std::uint64_t{0});
  });
  entry(14, "ThrowNew", [this](Call& c) {
    vm_.log(std::string("the game threw ") + c.text(2));
    c.returns(std::uint64_t{0});
  });
  entry(15, "ExceptionOccurred", [](Call& c) { c.returns(std::uint64_t{0}); });
  entry(16, "ExceptionDescribe", [](Call&) {});
  entry(17, "ExceptionClear", [](Call&) {});
  entry(18, "FatalError",
        [](Call& c) { c.stop(std::string("the game's Java side failed: ") + c.text(1)); });
  entry(19, "PushLocalFrame", [](Call& c) { c.returns(kOk); });
  entry(20, "PopLocalFrame", [](Call& c) { c.returns(c.u64(1)); });
  entry(21, "NewGlobalRef", [](Call& c) { c.returns(c.u64(1)); });
  entry(22, "DeleteGlobalRef", [](Call&) {});
  entry(23, "DeleteLocalRef", [](Call&) {});
  entry(24, "IsSameObject", [](Call& c) { c.returns(std::uint64_t{c.u64(1) == c.u64(2)}); });
  entry(25, "NewLocalRef", [](Call& c) { c.returns(c.u64(1)); });
  entry(26, "EnsureLocalCapacity", [](Call& c) { c.returns(kOk); });
  entry(27, "AllocObject",
        [this, className](Call& c) { c.returns(vm_.make({className(c.u64(1)), {}, {}})); });
  auto construct = [this, className, method](
                       Call& c, const std::function<std::vector<Value>(const Signature&)>& args) {
    auto m = method(c.u64(2));
    auto object = vm_.make({className(c.u64(1)), {}, {}});
    if (m) invoke(*m, object, args(Signature::parse(m->signature)));
    c.returns(object);
  };
  entry(28, "NewObject", [construct](Call& c) {
    construct(c, [&c](const Signature& s) {
      libc::CallArguments a(c, 3);
      return read(s, a);
    });
  });
  entry(29, "NewObjectV", [construct](Call& c) {
    construct(c, [&c](const Signature& s) {
      libc::VaList a(c.u64(3));
      return read(s, a);
    });
  });
  entry(30, "NewObjectA", [construct](Call& c) {
    construct(c,
              [&c](const Signature& s) { return readArray(s, c.pointer<const std::uint64_t>(3)); });
  });
  entry(31, "GetObjectClass",
        [this](Call& c) { c.returns(vm_.classHandle(vm_.classOf(c.u64(1)))); });
  entry(32, "IsInstanceOf", [this, className](Call& c) {
    c.returns(std::uint64_t{c.u64(1) != 0 && vm_.isInstance(c.u64(1), className(c.u64(2)))});
  });
  entry(33, "GetMethodID", [this, className](Call& c) {
    c.returns(methodId({className(c.u64(1)), c.text(2), c.text(3), false}));
  });
  entry(113, "GetStaticMethodID", [this, className](Call& c) {
    c.returns(methodId({className(c.u64(1)), c.text(2), c.text(3), true}));
  });
  entry(94, "GetFieldID", [this, className](Call& c) {
    c.returns(fieldId({className(c.u64(1)), c.text(2), c.text(3), false}));
  });
  entry(144, "GetStaticFieldID", [this, className](Call& c) {
    c.returns(fieldId({className(c.u64(1)), c.text(2), c.text(3), true}));
  });

  // Call<Type>Method in its three forms, for instance, nonvirtual and static methods
  for (std::size_t t = 0; t < kTypes.size(); ++t) {
    char code = kTypeCodes.at(t);
    std::string type = kTypes.at(t);
    struct Kind {
      std::size_t base;
      std::string name;
      int method;
      int self;
    };
    for (const auto& kind : {Kind{kCall, "Call" + type + "Method", 2, 1},
                             Kind{kCallNonvirtual, "CallNonvirtual" + type + "Method", 3, 1},
                             Kind{kCallStatic, "CallStatic" + type + "Method", 2, -1}}) {
      auto call = [this, method, code, kind](Call& c, int form) {
        auto m = method(c.u64(kind.method));
        if (!m) {
          c.stop("the game called a Java method with an unknown method id");
          return;
        }
        auto s = Signature::parse(m->signature);
        std::vector<Value> args;
        auto first = kind.method + 1;
        if (form == 0) {
          libc::CallArguments a(c, first);
          args = read(s, a);
        } else if (form == 1) {
          libc::VaList a(c.u64(first));
          args = read(s, a);
        } else
          args = readArray(s, c.pointer<const std::uint64_t>(first));
        auto result = invoke(*m, kind.self < 0 ? 0 : c.u64(kind.self), args);
        answer(c, code, result);
      };
      entry(kind.base + 3 * t, kind.name, [call](Call& c) { call(c, 0); });
      entry(kind.base + 3 * t + 1, kind.name + "V", [call](Call& c) { call(c, 1); });
      entry(kind.base + 3 * t + 2, kind.name + "A", [call](Call& c) { call(c, 2); });
    }
    if (t == kTypes.size() - 1) break;  // no Void fields
    entry(kGetField + t, "Get" + type + "Field", [this, field, code](Call& c) {
      auto f = field(c.u64(2));
      auto* o = vm_.object(c.u64(1));
      Value v{};
      if (f && o != nullptr) {
        auto found = o->fields.find(f->name);
        if (found != o->fields.end()) v = found->second;
      }
      answer(c, code, v);
    });
    entry(kSetField + t, "Set" + type + "Field", [this, field, code](Call& c) {
      auto f = field(c.u64(2));
      auto* o = vm_.object(c.u64(1));
      if (f && o != nullptr) {
        o->fields[f->name] = code == 'F'   ? Value{c.registers().v(0) & 0xFFFFFFFFU}
                             : code == 'D' ? Value{c.registers().v(0)}
                                           : Value{c.u64(3)};
      }
    });
    entry(kGetStaticField + t, "GetStatic" + type + "Field", [this, field, code](Call& c) {
      auto f = field(c.u64(2));
      Value v{};
      if (f) {
        std::lock_guard guard(lock_);
        auto found = statics_.find(f->className + "." + f->name);
        if (found != statics_.end()) v = found->second;
      }
      answer(c, code, v);
    });
    entry(kSetStaticField + t, "SetStatic" + type + "Field", [this, field, code](Call& c) {
      auto f = field(c.u64(2));
      if (f) {
        std::lock_guard guard(lock_);
        statics_[f->className + "." + f->name] = code == 'F'
                                                     ? Value{c.registers().v(0) & 0xFFFFFFFFU}
                                                 : code == 'D' ? Value{c.registers().v(0)}
                                                               : Value{c.u64(3)};
      }
    });
  }

  // strings
  entry(163, "NewString",
        [this](Call& c) { c.returns(vm_.string(utf8(c.pointer<const char16_t>(1), c.u64(2)))); });
  entry(164, "GetStringLength",
        [this](Call& c) { c.returns(utf16(vm_.text(c.u64(1)).value_or("")).size()); });
  entry(165, "GetStringChars", [this](Call& c) {
    auto text = utf16(vm_.text(c.u64(1)).value_or(""));
    auto* copy = static_cast<char16_t*>(
        std::calloc(text.size() + 1, sizeof(char16_t)));  // NOLINT(cppcoreguidelines-no-malloc)
    std::copy_n(text.data(), text.size(), copy);
    if (c.u64(2) != 0) *c.pointer<std::uint8_t>(2) = 1;
    c.returns(copy);
  });
  entry(166, "ReleaseStringChars",
        [](Call& c) { std::free(c.pointer<void>(2)); });  // NOLINT(cppcoreguidelines-no-malloc)
  entry(167, "NewStringUTF",
        [this](Call& c) { c.returns(c.u64(1) == 0 ? 0 : vm_.string(c.text(1))); });
  entry(168, "GetStringUTFLength",
        [this](Call& c) { c.returns(vm_.text(c.u64(1)).value_or("").size()); });
  entry(169, "GetStringUTFChars", [this](Call& c) {
    auto text = vm_.text(c.u64(1)).value_or("");
    auto* copy =
        static_cast<char*>(std::malloc(text.size() + 1));  // NOLINT(cppcoreguidelines-no-malloc)
    std::memcpy(copy, text.c_str(), text.size() + 1);
    if (c.u64(2) != 0) *c.pointer<std::uint8_t>(2) = 1;
    c.returns(copy);
  });
  entry(170, "ReleaseStringUTFChars",
        [](Call& c) { std::free(c.pointer<void>(2)); });  // NOLINT(cppcoreguidelines-no-malloc)
  entry(220, "GetStringRegion", [this](Call& c) {
    auto text = utf16(vm_.text(c.u64(1)).value_or(""));
    auto start = std::min<std::size_t>(c.u64(2), text.size());
    auto n = std::min<std::size_t>(c.u64(3), text.size() - start);
    std::memcpy(c.pointer<void>(4), text.data() + start, n * sizeof(char16_t));
  });
  entry(221, "GetStringUTFRegion", [this](Call& c) {
    auto text = vm_.text(c.u64(1)).value_or("");
    auto start = std::min<std::size_t>(c.u64(2), text.size());
    auto n = std::min<std::size_t>(c.u64(3), text.size() - start);
    std::memcpy(c.pointer<void>(4), text.data() + start, n);
    c.pointer<char>(4)[n] = '\0';
  });
  entry(224, "GetStringCritical", [this](Call& c) {
    auto text = utf16(vm_.text(c.u64(1)).value_or(""));
    auto* copy = static_cast<char16_t*>(
        std::calloc(text.size() + 1, sizeof(char16_t)));  // NOLINT(cppcoreguidelines-no-malloc)
    std::copy_n(text.data(), text.size(), copy);
    c.returns(copy);
  });
  entry(225, "ReleaseStringCritical",
        [](Call& c) { std::free(c.pointer<void>(2)); });  // NOLINT(cppcoreguidelines-no-malloc)

  // arrays
  entry(171, "GetArrayLength", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    std::size_t n = 0;
    if (o != nullptr) {
      if (const auto* p = std::get_if<PrimitiveArray>(&o->data))
        n = p->length();
      else if (const auto* a = std::get_if<std::vector<Handle>>(&o->data))
        n = a->size();
    }
    c.returns(n);
  });
  entry(172, "NewObjectArray", [this](Call& c) {
    c.returns(vm_.make({"[L" + vm_.className(c.u64(2)).value_or("java/lang/Object") + ";",
                        std::vector<Handle>(c.u64(1), c.u64(3)),
                        {}}));
  });
  entry(173, "GetObjectArrayElement", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    const auto* a = o == nullptr ? nullptr : std::get_if<std::vector<Handle>>(&o->data);
    c.returns(a != nullptr && c.u64(2) < a->size() ? (*a)[c.u64(2)] : 0);
  });
  entry(174, "SetObjectArrayElement", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    auto* a = o == nullptr ? nullptr : std::get_if<std::vector<Handle>>(&o->data);
    if (a != nullptr && c.u64(2) < a->size()) (*a)[c.u64(2)] = c.u64(3);
  });
  for (std::size_t p = 0; p < kPrimitives.size(); ++p) {
    char type = kPrimitives.at(p);
    std::string name = kPrimitiveNames.at(p);
    entry(kNewArray + p, "New" + name + "Array", [this, type](Call& c) {
      c.returns(
          vm_.make({std::string("[") + type,
                    PrimitiveArray{type, std::vector<std::uint8_t>(c.u64(1) * elementSize(type))},
                    {}}));
    });
    // the elements are the array's own bytes: the game writes them in place
    entry(kGetElements + p, "Get" + name + "ArrayElements", [this](Call& c) {
      auto* o = vm_.object(c.u64(1));
      auto* a = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
      if (c.u64(2) != 0) *c.pointer<std::uint8_t>(2) = 0;
      c.returns(a == nullptr ? nullptr : a->bytes.data());
    });
    entry(kReleaseElements + p, "Release" + name + "ArrayElements", [](Call&) {});
    entry(kGetRegion + p, "Get" + name + "ArrayRegion", [this, type](Call& c) {
      auto* o = vm_.object(c.u64(1));
      auto* a = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
      auto size = elementSize(type);
      if (a != nullptr && (c.u64(2) + c.u64(3)) * size <= a->bytes.size()) {
        std::memcpy(c.pointer<void>(4), a->bytes.data() + c.u64(2) * size, c.u64(3) * size);
      }
    });
    entry(kSetRegion + p, "Set" + name + "ArrayRegion", [this, type](Call& c) {
      auto* o = vm_.object(c.u64(1));
      auto* a = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
      auto size = elementSize(type);
      if (a != nullptr && (c.u64(2) + c.u64(3)) * size <= a->bytes.size()) {
        std::memcpy(a->bytes.data() + c.u64(2) * size, c.pointer<const void>(4), c.u64(3) * size);
      }
    });
  }
  entry(222, "GetPrimitiveArrayCritical", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    auto* a = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
    if (c.u64(2) != 0) *c.pointer<std::uint8_t>(2) = 0;
    c.returns(a == nullptr ? nullptr : a->bytes.data());
  });
  entry(223, "ReleasePrimitiveArrayCritical", [](Call&) {});

  // natives, monitors, the VM, buffers
  entry(215, "RegisterNatives", [this, className](Call& c) {
    auto cls = className(c.u64(1));
    const auto* table = c.pointer<const std::uint64_t>(2);
    std::lock_guard guard(lock_);
    for (std::uint64_t i = 0; i < c.u64(3); ++i) {
      const auto* entryWords = table + i * (kNativeMethodSize / 8);
      std::string name =
          reinterpret_cast<const char*>(entryWords[0]);  // NOLINT(performance-no-int-to-ptr)
      std::string key = cls;
      key.append(".").append(name);
      natives_[key] = entryWords[2];
    }
    c.returns(kOk);
  });
  entry(216, "UnregisterNatives", [](Call& c) { c.returns(kOk); });
  entry(217, "MonitorEnter", [](Call& c) { c.returns(kOk); });
  entry(218, "MonitorExit", [](Call& c) { c.returns(kOk); });
  entry(219, "GetJavaVM", [this](Call& c) {
    *c.pointer<std::uint64_t>(1) = javaVm_;
    c.returns(kOk);
  });
  entry(226, "NewWeakGlobalRef", [](Call& c) { c.returns(c.u64(1)); });
  entry(227, "DeleteWeakGlobalRef", [](Call&) {});
  entry(228, "ExceptionCheck", [](Call& c) { c.returns(std::uint64_t{0}); });
  entry(229, "NewDirectByteBuffer", [this](Call& c) {
    c.returns(vm_.make({"java/nio/DirectByteBuffer", DirectBuffer{c.u64(1), c.i64(2)}, {}}));
  });
  entry(230, "GetDirectBufferAddress", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    const auto* b = o == nullptr ? nullptr : std::get_if<DirectBuffer>(&o->data);
    c.returns(b == nullptr ? 0 : b->address);
  });
  entry(231, "GetDirectBufferCapacity", [this](Call& c) {
    auto* o = vm_.object(c.u64(1));
    const auto* b = o == nullptr ? nullptr : std::get_if<DirectBuffer>(&o->data);
    c.returns(b == nullptr ? static_cast<std::uint64_t>(-1)
                           : static_cast<std::uint64_t>(b->capacity));
  });
  entry(232, "GetObjectRefType", [](Call& c) { c.returns(kGlobalReference); });

  // the JavaVM: one environment for every thread
  auto vmEntry = [this](std::size_t index, const std::string& name, HostFunction function) {
    entry(kEnvEntries + index, "VM." + name, std::move(function));
  };
  vmEntry(3, "DestroyJavaVM", [](Call& c) { c.returns(kOk); });
  vmEntry(4, "AttachCurrentThread", [this](Call& c) {
    *c.pointer<std::uint64_t>(1) = env_;
    c.returns(kOk);
  });
  vmEntry(5, "DetachCurrentThread", [](Call& c) { c.returns(kOk); });
  vmEntry(6, "GetEnv", [this](Call& c) {
    *c.pointer<std::uint64_t>(1) = env_;
    c.returns(kOk);
  });
  vmEntry(7, "AttachCurrentThreadAsDaemon", [this](Call& c) {
    *c.pointer<std::uint64_t>(1) = env_;
    c.returns(kOk);
  });
}

}  // namespace rr3::engine::jni
