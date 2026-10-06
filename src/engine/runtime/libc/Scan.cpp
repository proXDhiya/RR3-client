// sscanf and vsscanf: reading numbers and words out of text into the guest's pointers.
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>

#include "engine/runtime/libc/Families.h"
#include "engine/runtime/libc/Format.h"

namespace rr3::engine::libc {
namespace {

template <typename T>
void store(std::uint64_t address, T value) {
  // NOLINTNEXTLINE(performance-no-int-to-ptr): guest addresses are host addresses
  std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
}

void storeInteger(std::uint64_t address, const std::string& length, std::uint64_t value) {
  if (length == "hh")
    store<std::uint8_t>(address, static_cast<std::uint8_t>(value));
  else if (length == "h")
    store<std::uint16_t>(address, static_cast<std::uint16_t>(value));
  else if (length.empty())
    store<std::uint32_t>(address, static_cast<std::uint32_t>(value));
  else
    store<std::uint64_t>(address, value);
}

// the set of a %[...] conversion: the characters it takes, or those it does not after ^
struct Set {
  bool negated = false;
  std::string characters;
  bool has(char c) const { return (characters.find(c) != std::string::npos) != negated; }
};

}  // namespace

// The number of conversions stored, or -1 when the text ended before the first one (EOF).
std::int64_t scan(const char* text, const char* format, Arguments& arguments, std::size_t* used) {
  const char* in = text;
  auto done = [&in, text, used](std::int64_t n) {
    if (used != nullptr) *used = static_cast<std::size_t>(in - text);
    return n;
  };
  std::int64_t stored = 0;
  bool converted = false;
  for (const char* f = format; *f != '\0'; ++f) {
    if (std::isspace(static_cast<unsigned char>(*f)) != 0) {
      while (std::isspace(static_cast<unsigned char>(*in)) != 0) ++in;
      continue;
    }
    if (*f != '%' || f[1] == '%') {
      if (*f == '%') ++f;
      if (*in != *f) break;
      ++in;
      continue;
    }
    ++f;
    bool skip = *f == '*';
    if (skip) ++f;
    std::size_t width = 0;
    while (std::isdigit(static_cast<unsigned char>(*f)) != 0)
      width = width * 10 + static_cast<std::size_t>(*f++ - '0');
    std::string length;
    while (*f != '\0' && std::strchr("hlLqjzt", *f) != nullptr) length.push_back(*f++);
    char type = *f;
    if (type == '\0') break;
    if (type == 'n') {
      if (!skip) storeInteger(arguments.integer(), length, static_cast<std::uint64_t>(in - text));
      continue;
    }
    if (type != 'c' && type != '[') {
      while (std::isspace(static_cast<unsigned char>(*in)) != 0) ++in;
    }
    if (*in == '\0') {
      return done(converted ? stored : -1);
    }
    std::string field = width == 0 ? std::string(in) : std::string(in, strnlen(in, width));
    char* end = nullptr;
    switch (type) {
      case 'd':
      case 'i':
      case 'u':
      case 'x':
      case 'X':
      case 'o': {
        int base = type == 'd' || type == 'u' ? 10 : type == 'i' ? 0 : type == 'o' ? 8 : 16;
        errno = 0;
        auto value = type == 'd' || type == 'i'
                         ? static_cast<std::uint64_t>(std::strtoll(field.c_str(), &end, base))
                         : std::strtoull(field.c_str(), &end, base);
        if (end == field.c_str()) return done(stored);
        in += end - field.c_str();
        if (!skip) {
          storeInteger(arguments.integer(), length, value);
          ++stored;
        }
        break;
      }
      case 'f':
      case 'e':
      case 'g':
      case 'E':
      case 'G':
      case 'a': {
        double value = std::strtod(field.c_str(), &end);
        if (end == field.c_str()) return done(stored);
        in += end - field.c_str();
        if (!skip) {
          auto address = arguments.integer();
          if (length.empty())
            store<float>(address, static_cast<float>(value));
          else
            store<double>(address, value);
          ++stored;
        }
        break;
      }
      case 's': {
        std::size_t n = 0;
        while (n < field.size() && std::isspace(static_cast<unsigned char>(field[n])) == 0) ++n;
        if (!skip) {
          auto address = arguments.integer();
          std::memcpy(reinterpret_cast<void*>(address), field.data(), n);  // NOLINT
          store<char>(address + n, '\0');
          ++stored;
        }
        in += n;
        break;
      }
      case 'c': {
        std::size_t n = width == 0 ? 1 : width;
        if (field.size() < n) return done(stored);
        if (!skip) {
          std::memcpy(reinterpret_cast<void*>(arguments.integer()), field.data(), n);  // NOLINT
          ++stored;
        }
        in += n;
        break;
      }
      case '[': {
        Set set;
        ++f;
        if (*f == '^') {
          set.negated = true;
          ++f;
        }
        if (*f == ']') {
          set.characters.push_back(']');
          ++f;
        }
        // a-z is a range, as bionic reads it; a '-' first or last is itself
        while (*f != '\0' && *f != ']') {
          if (f[1] == '-' && f[2] != '\0' && f[2] != ']' &&
              static_cast<unsigned char>(f[2]) >= static_cast<unsigned char>(*f)) {
            for (int ch = static_cast<unsigned char>(*f); ch <= static_cast<unsigned char>(f[2]); ++ch) {
              set.characters.push_back(static_cast<char>(ch));
            }
            f += 3;
          } else {
            set.characters.push_back(*f++);
          }
        }
        std::size_t n = 0;
        while (n < field.size() && set.has(field[n])) ++n;
        if (n == 0) return done(stored);
        if (!skip) {
          auto address = arguments.integer();
          std::memcpy(reinterpret_cast<void*>(address), field.data(), n);  // NOLINT
          store<char>(address + n, '\0');
          ++stored;
        }
        in += n;
        break;
      }
      default:
        return done(stored);
    }
    converted = true;
  }
  return done(stored);
}

void installScan(Runtime& r) {
  r.function("sscanf", [](Call& c) {
    CallArguments args(c, 2);
    c.returns(static_cast<std::uint64_t>(scan(c.text(0), c.text(1), args)));
  });
  r.function("vsscanf", [](Call& c) {
    VaList args(c.u64(2));
    c.returns(static_cast<std::uint64_t>(scan(c.text(0), c.text(1), args)));
  });
}

}  // namespace rr3::engine::libc
