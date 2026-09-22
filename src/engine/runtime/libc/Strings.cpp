// string.h and its _chk variants, ctype.h, number conversions, wide strings: the host's C library
// does the same work, and guest pointers are host pointers.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <vector>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// a _chk variant writes at most destinationSize bytes, or the game stops as Android stops it
bool fits(Call& call, std::uint64_t length, std::uint64_t destinationSize, const char* name) {
  if (length > destinationSize) {
    call.stop(std::string(name) + " would write past the end of its buffer");
    return false;
  }
  return true;
}

std::uint32_t& randomState() {
  static std::uint32_t seed = 1;
  return seed;
}

}  // namespace

void installStrings(Runtime& r) {
  r.function("memcpy", [](Call& c) {
    c.returns(std::memcpy(c.pointer<void>(0), c.pointer<void>(1), c.u64(2)));
  });
  r.function("memmove", [](Call& c) {
    c.returns(std::memmove(c.pointer<void>(0), c.pointer<void>(1), c.u64(2)));
  });
  r.function("memset",
             [](Call& c) { c.returns(std::memset(c.pointer<void>(0), c.i32(1), c.u64(2))); });
  r.function("memcmp", [](Call& c) {
    c.returns(
        static_cast<std::uint64_t>(std::memcmp(c.pointer<void>(0), c.pointer<void>(1), c.u64(2))));
  });
  r.function("memchr",
             [](Call& c) { c.returns(std::memchr(c.pointer<void>(0), c.i32(1), c.u64(2))); });
  r.function("memrchr", [](Call& c) {
    auto* bytes = c.pointer<const unsigned char>(0);
    for (auto n = c.u64(2); n > 0; --n) {
      if (bytes[n - 1] == static_cast<unsigned char>(c.i32(1))) {
        c.returns(bytes + n - 1);
        return;
      }
    }
    c.returns(std::uint64_t{0});
  });
  r.function("__memcpy_chk", [](Call& c) {
    if (fits(c, c.u64(2), c.u64(3), "memcpy"))
      c.returns(std::memcpy(c.pointer<void>(0), c.pointer<void>(1), c.u64(2)));
  });
  r.function("__memmove_chk", [](Call& c) {
    if (fits(c, c.u64(2), c.u64(3), "memmove"))
      c.returns(std::memmove(c.pointer<void>(0), c.pointer<void>(1), c.u64(2)));
  });
  r.function("__memset_chk", [](Call& c) {
    if (fits(c, c.u64(2), c.u64(3), "memset"))
      c.returns(std::memset(c.pointer<void>(0), c.i32(1), c.u64(2)));
  });

  r.function("strlen", [](Call& c) { c.returns(std::strlen(c.text(0))); });
  r.function("__strlen_chk", [](Call& c) { c.returns(std::strlen(c.text(0))); });
  r.function("strnlen", [](Call& c) { c.returns(strnlen(c.text(0), c.u64(1))); });
  r.function("strcmp", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strcmp(c.text(0), c.text(1))));
  });
  r.function("strncmp", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strncmp(c.text(0), c.text(1), c.u64(2))));
  });
  r.function("strcasecmp", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(strcasecmp(c.text(0), c.text(1))));
  });
  r.function("strncasecmp", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(strncasecmp(c.text(0), c.text(1), c.u64(2))));
  });
  r.function("strcpy",
             [](Call& c) { c.returns(std::strcpy(c.pointer<char>(0), c.text(1))); });  // NOLINT
  r.function("__strcpy_chk", [](Call& c) {
    if (fits(c, std::strlen(c.text(1)) + 1, c.u64(2), "strcpy"))
      c.returns(std::strcpy(c.pointer<char>(0), c.text(1)));  // NOLINT
  });
  r.function("strncpy",
             [](Call& c) { c.returns(std::strncpy(c.pointer<char>(0), c.text(1), c.u64(2))); });
  r.function("__strncpy_chk", [](Call& c) {
    if (fits(c, c.u64(2), c.u64(3), "strncpy"))
      c.returns(std::strncpy(c.pointer<char>(0), c.text(1), c.u64(2)));
  });
  r.function("__strncpy_chk2", [](Call& c) {
    if (fits(c, c.u64(2), c.u64(3), "strncpy"))
      c.returns(std::strncpy(c.pointer<char>(0), c.text(1), c.u64(2)));
  });
  r.function("strcat",
             [](Call& c) { c.returns(std::strcat(c.pointer<char>(0), c.text(1))); });  // NOLINT
  r.function("__strcat_chk", [](Call& c) {
    if (fits(c, std::strlen(c.text(0)) + std::strlen(c.text(1)) + 1, c.u64(2), "strcat"))
      c.returns(std::strcat(c.pointer<char>(0), c.text(1)));  // NOLINT
  });
  r.function("strchr", [](Call& c) { c.returns(std::strchr(c.text(0), c.i32(1))); });
  r.function("__strchr_chk", [](Call& c) { c.returns(std::strchr(c.text(0), c.i32(1))); });
  r.function("strrchr", [](Call& c) { c.returns(std::strrchr(c.text(0), c.i32(1))); });
  r.function("__strrchr_chk", [](Call& c) { c.returns(std::strrchr(c.text(0), c.i32(1))); });
  r.function("strstr", [](Call& c) { c.returns(std::strstr(c.text(0), c.text(1))); });
  r.function("strpbrk", [](Call& c) { c.returns(std::strpbrk(c.text(0), c.text(1))); });
  r.function("strspn", [](Call& c) { c.returns(std::strspn(c.text(0), c.text(1))); });
  r.function("strcspn", [](Call& c) { c.returns(std::strcspn(c.text(0), c.text(1))); });
  // strerror: Linux's texts, which are Android's
  r.function("strerror",
             [](Call& c) { c.returns(std::strerror(c.i32(0))); });  // NOLINT(concurrency-mt-unsafe)
  r.function("strerror_r", [](Call& c) {
    std::strncpy(c.pointer<char>(1), std::strerror(c.i32(0)),
                 c.u64(2));  // NOLINT(concurrency-mt-unsafe)
    if (c.u64(2) > 0) c.pointer<char>(1)[c.u64(2) - 1] = '\0';
    c.returns(std::uint64_t{0});
  });
  r.function("strdup", [](Call& c) { c.returns(strdup(c.text(0))); });
  r.function("strtok",
             [](Call& c) { c.returns(std::strtok(c.pointer<char>(0), c.text(1))); });  // NOLINT
  r.function("strtok_r", [](Call& c) {
    c.returns(strtok_r(c.pointer<char>(0), c.text(1), c.pointer<char*>(2)));
  });
  r.function("basename", [](Call& c) {
    const char* slash = std::strrchr(c.text(0), '/');
    c.returns(slash != nullptr ? slash + 1 : c.text(0));
  });

  // ctype: Android's "C" locale, the same as the host's for the ASCII range
  r.function("isalnum",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::isalnum(c.i32(0)))); });
  r.function("isspace",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::isspace(c.i32(0)))); });
  r.function("isupper",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::isupper(c.i32(0)))); });
  r.function("isxdigit",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::isxdigit(c.i32(0)))); });
  r.function("tolower",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::tolower(c.i32(0)))); });
  r.function("toupper",
             [](Call& c) { c.returns(static_cast<std::uint64_t>(std::toupper(c.i32(0)))); });
  for (const char* name :
       {"isdigit_l", "islower_l", "isupper_l", "isxdigit_l", "tolower_l", "toupper_l"}) {
    std::string n(name);
    r.function(n, [n](Call& c) {
      int ch = c.i32(0);
      int out = n == "isdigit_l"    ? std::isdigit(ch)
                : n == "islower_l"  ? std::islower(ch)
                : n == "isupper_l"  ? std::isupper(ch)
                : n == "isxdigit_l" ? std::isxdigit(ch)
                : n == "tolower_l"  ? std::tolower(ch)
                                    : std::toupper(ch);
      c.returns(static_cast<std::uint64_t>(out));
    });
  }

  // conversions
  // atoi and atol answer as Android does, without an error report
  r.function("atoi", [](Call& c) {
    c.returns(
        static_cast<std::uint64_t>(static_cast<std::int32_t>(std::strtol(c.text(0), nullptr, 10))));
  });
  r.function("atol", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strtol(c.text(0), nullptr, 10)));
  });
  r.function("atof", [](Call& c) { c.returnsDouble(std::atof(c.text(0))); });  // NOLINT
  r.function("strtol", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strtol(c.text(0), c.pointer<char*>(1), c.i32(2))));
  });
  r.function("strtoll", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strtoll(c.text(0), c.pointer<char*>(1), c.i32(2))));
  });
  r.function("strtoll_l", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strtoll(c.text(0), c.pointer<char*>(1), c.i32(2))));
  });
  r.function("strtoul",
             [](Call& c) { c.returns(std::strtoul(c.text(0), c.pointer<char*>(1), c.i32(2))); });
  r.function("strtoull",
             [](Call& c) { c.returns(std::strtoull(c.text(0), c.pointer<char*>(1), c.i32(2))); });
  r.function("strtoull_l",
             [](Call& c) { c.returns(std::strtoull(c.text(0), c.pointer<char*>(1), c.i32(2))); });
  r.function("strtod",
             [](Call& c) { c.returnsDouble(std::strtod(c.text(0), c.pointer<char*>(1))); });
  r.function("strtof",
             [](Call& c) { c.returnsFloat(std::strtof(c.text(0), c.pointer<char*>(1))); });

  // qsort: the elements are sorted in a copy, the game's comparator called for each comparison
  r.function("qsort", [](Call& c) {
    auto* base = c.pointer<std::uint8_t>(0);
    auto count = c.u64(1);
    auto size = c.u64(2);
    auto compare = c.u64(3);
    if (count < 2 || size == 0) {
      return;
    }
    std::vector<std::vector<std::uint8_t>> items(count);
    for (std::uint64_t i = 0; i < count; ++i) {
      items[i].assign(base + i * size, base + (i + 1) * size);
    }
    bool failed = false;
    std::stable_sort(items.begin(), items.end(), [&](const auto& a, const auto& b) {
      if (failed) {
        return false;
      }
      auto order = c.callGuest(compare, {reinterpret_cast<std::uint64_t>(a.data()),
                                         reinterpret_cast<std::uint64_t>(b.data())});
      failed = !order.has_value();
      return !failed && static_cast<std::int32_t>(*order) < 0;
    });
    if (failed) {
      return;  // the comparator stopped the game: its reason stands
    }
    for (std::uint64_t i = 0; i < count; ++i) {
      std::memcpy(base + i * size, items[i].data(), size);
    }
  });
  // rand: a fixed generator, so two runs of the game see the same sequence from one seed
  r.function("srand", [](Call& c) { randomState() = c.u32(0); });
  r.function("rand", [](Call& c) {
    auto& seed = randomState();
    seed = seed * 1103515245U + 12345U;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    c.returns(std::uint64_t{(seed >> 16U) & 0x7FFFU});
  });

  // wide strings: Android's wchar_t is 32 bits, as the host's on Linux
  static_assert(sizeof(wchar_t) == 4, "Android's wchar_t is 4 bytes");
  r.function("wcslen", [](Call& c) { c.returns(std::wcslen(c.pointer<const wchar_t>(0))); });
  r.function("wmemcpy", [](Call& c) {
    c.returns(std::wmemcpy(c.pointer<wchar_t>(0), c.pointer<const wchar_t>(1), c.u64(2)));
  });
  r.function("wmemmove", [](Call& c) {
    c.returns(std::wmemmove(c.pointer<wchar_t>(0), c.pointer<const wchar_t>(1), c.u64(2)));
  });
  r.function("wmemset", [](Call& c) {
    c.returns(std::wmemset(c.pointer<wchar_t>(0), static_cast<wchar_t>(c.u32(1)), c.u64(2)));
  });
  r.function("wmemcmp", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(
        std::wmemcmp(c.pointer<const wchar_t>(0), c.pointer<const wchar_t>(1), c.u64(2))));
  });
  r.function("wmemchr", [](Call& c) {
    c.returns(std::wmemchr(c.pointer<const wchar_t>(0), static_cast<wchar_t>(c.u32(1)), c.u64(2)));
  });
}

}  // namespace rr3::engine::libc
