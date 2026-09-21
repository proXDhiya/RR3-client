#include "engine/runtime/libc/Format.h"

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr int kIntegerRegisters = 8;
constexpr int kVectorRegisters = 8;
constexpr int kVectorSlot = 16;
constexpr int kSlot = 8;

template <typename T>
T load(const std::uint8_t* at) {
  T value{};
  std::memcpy(&value, at, sizeof(T));
  return value;
}

std::uint8_t* bytes(std::uint64_t address) {
  return reinterpret_cast<std::uint8_t*>(address);  // NOLINT(performance-no-int-to-ptr)
}

}  // namespace

std::uint64_t CallArguments::fromStack() {
  auto value =
      load<std::uint64_t>(bytes(call_.registers().sp() + std::uint64_t(stackSlot_) * kSlot));
  ++stackSlot_;
  return value;
}

std::uint64_t CallArguments::integer() {
  return next_ < kIntegerRegisters ? call_.u64(next_++) : fromStack();
}

double CallArguments::floating() {
  if (nextVector_ < kVectorRegisters) {
    return call_.d(nextVector_++);
  }
  return std::bit_cast<double>(fromStack());
}

VaList::VaList(std::uint64_t address) {
  const std::uint8_t* list = bytes(address);
  stack_ = bytes(load<std::uint64_t>(list));
  generalTop_ = bytes(load<std::uint64_t>(list + 8));
  vectorTop_ = bytes(load<std::uint64_t>(list + 16));
  generalOffset_ = load<std::int32_t>(list + 24);
  vectorOffset_ = load<std::int32_t>(list + 28);
}

std::uint64_t VaList::integer() {
  if (generalOffset_ < 0) {
    auto value = load<std::uint64_t>(generalTop_ + generalOffset_);
    generalOffset_ += kSlot;
    return value;
  }
  auto value = load<std::uint64_t>(stack_);
  stack_ += kSlot;
  return value;
}

double VaList::floating() {
  if (vectorOffset_ < 0) {
    auto value = load<double>(vectorTop_ + vectorOffset_);
    vectorOffset_ += kVectorSlot;
    return value;
  }
  auto value = load<double>(stack_);
  stack_ += kSlot;
  return value;
}

std::string format(const char* text, Arguments& arguments) {
  std::string out;
  if (text == nullptr) {
    return out;
  }
  for (const char* p = text; *p != '\0'; ++p) {
    if (*p != '%') {
      out.push_back(*p);
      continue;
    }
    // one conversion: %[flags][width][.precision][length]type, rebuilt for the host's snprintf
    std::string spec = "%";
    ++p;
    while (*p != '\0' && std::strchr("-+ #0'", *p) != nullptr) {
      spec.push_back(*p++);
    }
    if (*p == '*') {
      spec += std::to_string(static_cast<int>(arguments.integer()));
      ++p;
    }
    while (*p >= '0' && *p <= '9') {
      spec.push_back(*p++);
    }
    if (*p == '.') {
      spec.push_back(*p++);
      if (*p == '*') {
        spec += std::to_string(static_cast<int>(arguments.integer()));
        ++p;
      }
      while (*p >= '0' && *p <= '9') {
        spec.push_back(*p++);
      }
    }
    std::string length;
    while (*p != '\0' && std::strchr("hlLqjzt", *p) != nullptr) {
      length.push_back(*p++);
    }
    char type = *p;
    if (type == '\0') {
      break;
    }
    char buffer[512];  // NOLINT(modernize-avoid-c-arrays): snprintf's buffer
    int written = 0;
    switch (type) {
      case '%':
        out.push_back('%');
        continue;
      case 'd':
      case 'i': {
        auto raw = arguments.integer();
        long long value = length.empty() || length == "h" || length == "hh"
                              ? static_cast<long long>(static_cast<std::int32_t>(raw))
                              : static_cast<long long>(raw);
        if (length == "h") value = static_cast<short>(value);
        if (length == "hh") value = static_cast<long long>((value & 0xFF) ^ 0x80) - 0x80;
        written = std::snprintf(buffer, sizeof(buffer), (spec + "lld").c_str(), value);
        break;
      }
      case 'u':
      case 'x':
      case 'X':
      case 'o': {
        auto raw = arguments.integer();
        unsigned long long value = length.empty() ? static_cast<std::uint32_t>(raw) : raw;
        if (length == "h") value = static_cast<unsigned short>(value);
        if (length == "hh") value = static_cast<unsigned char>(value);
        written = std::snprintf(buffer, sizeof(buffer), (spec + "ll" + type).c_str(), value);
        break;
      }
      case 'c':
        written = std::snprintf(buffer, sizeof(buffer), (spec + "c").c_str(),
                                static_cast<int>(arguments.integer()));
        break;
      case 'p':
        written = std::snprintf(buffer, sizeof(buffer), "0x%llx",
                                static_cast<unsigned long long>(arguments.integer()));
        break;
      case 's': {
        const char* string = reinterpret_cast<const char*>(arguments.integer());  // NOLINT
        std::string shown = string == nullptr ? "(null)" : string;
        // the host formats only the width and precision: the text can be longer than the buffer
        int needed = std::snprintf(nullptr, 0, (spec + "s").c_str(), shown.c_str());
        std::string piece(static_cast<std::size_t>(needed > 0 ? needed : 0) + 1, '\0');
        (void)std::snprintf(piece.data(), piece.size(), (spec + "s").c_str(), shown.c_str());
        piece.resize(static_cast<std::size_t>(needed > 0 ? needed : 0));
        out += piece;
        continue;
      }
      case 'f':
      case 'F':
      case 'e':
      case 'E':
      case 'g':
      case 'G':
      case 'a':
      case 'A':
        written =
            std::snprintf(buffer, sizeof(buffer), (spec + type).c_str(), arguments.floating());
        break;
      case 'n':
        arguments.integer();  // %n writes nothing here: the game never needs it
        continue;
      default:
        out += spec + length + type;
        continue;
    }
    if (written > 0) {
      out.append(buffer,
                 static_cast<std::size_t>(written) < sizeof(buffer) ? written : sizeof(buffer) - 1);
    }
  }
  return out;
}

namespace {

// writes text into a buffer of this size, cut and ended with a 0, and answers its full length
std::uint64_t place(const std::string& text, char* buffer, std::uint64_t size) {
  if (size > 0) {
    auto n = text.size() < size ? text.size() : size - 1;
    std::memcpy(buffer, text.data(), n);
    buffer[n] = '\0';
  }
  return text.size();
}

}  // namespace

void installFormat(Runtime& r) {
  r.function("snprintf", [](Call& c) {
    CallArguments args(c, 3);
    c.returns(place(format(c.text(2), args), c.pointer<char>(0), c.u64(1)));
  });
  r.function("sprintf", [](Call& c) {
    CallArguments args(c, 2);
    auto text = format(c.text(1), args);
    c.returns(place(text, c.pointer<char>(0), text.size() + 1));
  });
  r.function("vsnprintf", [](Call& c) {
    VaList args(c.u64(3));
    c.returns(place(format(c.text(2), args), c.pointer<char>(0), c.u64(1)));
  });
  r.function("__vsnprintf_chk", [](Call& c) {
    // (buffer, size, flags, destination size, format, va_list)
    if (c.u64(1) > c.u64(3)) {
      c.stop("vsnprintf would write past the end of its buffer");
      return;
    }
    VaList args(c.u64(5));
    c.returns(place(format(c.text(4), args), c.pointer<char>(0), c.u64(1)));
  });
  r.function("__vsprintf_chk", [](Call& c) {
    // (buffer, flags, destination size, format, va_list)
    VaList args(c.u64(4));
    auto text = format(c.text(3), args);
    if (text.size() + 1 > c.u64(2)) {
      c.stop("vsprintf would write past the end of its buffer");
      return;
    }
    c.returns(place(text, c.pointer<char>(0), text.size() + 1));
  });
  r.function("vasprintf", [](Call& c) {
    VaList args(c.u64(2));
    auto text = format(c.text(1), args);
    auto* copy =
        static_cast<char*>(std::malloc(text.size() + 1));  // NOLINT(cppcoreguidelines-no-malloc)
    place(text, copy, text.size() + 1);
    *c.pointer<char*>(0) = copy;
    c.returns(text.size());
  });
}

}  // namespace rr3::engine::libc
