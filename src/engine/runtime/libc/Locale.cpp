// Locales and multibyte text. Android's libc++ uses only the "C" locale, and Android's multibyte
// encoding is always UTF-8: a locale is one placeholder handle, and the conversions are UTF-8 here,
// whatever the host's own locale is.
#include <cctype>
#include <cerrno>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr std::uint64_t kIllegal = static_cast<std::uint64_t>(-1);
constexpr std::uint64_t kIncomplete = static_cast<std::uint64_t>(-2);
constexpr std::uint32_t kMaxCodePoint = 0x10FFFF;
constexpr std::uint64_t kMaxUtf8Bytes = 4;

// one UTF-8 character from at most n bytes: its code point and length, 0 for the end of text
struct Decoded {
  std::uint64_t length;  // kIllegal or kIncomplete on error
  std::uint32_t point;
};

Decoded decode(const unsigned char* s, std::uint64_t n) {
  if (n == 0) return {kIncomplete, 0};
  unsigned char lead = s[0];
  if (lead < 0x80) return {lead == 0 ? 0U : 1U, lead};
  std::uint64_t length = (lead & 0xE0) == 0xC0   ? 2
                         : (lead & 0xF0) == 0xE0 ? 3
                         : (lead & 0xF8) == 0xF0 ? 4
                                                 : 0;
  if (length == 0) return {kIllegal, 0};
  std::uint32_t point = lead & (0x7F >> length);
  for (std::uint64_t i = 1; i < length; ++i) {
    if (i >= n) return {kIncomplete, 0};
    if ((s[i] & 0xC0) != 0x80) return {kIllegal, 0};
    point = (point << 6U) | (s[i] & 0x3FU);
  }
  if (point > kMaxCodePoint) return {kIllegal, 0};
  return {length, point};
}

std::uint64_t encode(std::uint32_t point, char* out) {
  auto* o = reinterpret_cast<unsigned char*>(out);  // NOLINT
  if (point < 0x80) {
    o[0] = static_cast<unsigned char>(point);
    return 1;
  }
  if (point < 0x800) {
    o[0] = 0xC0 | (point >> 6U);
    o[1] = 0x80 | (point & 0x3FU);
    return 2;
  }
  if (point < 0x10000) {
    o[0] = 0xE0 | (point >> 12U);
    o[1] = 0x80 | ((point >> 6U) & 0x3FU);
    o[2] = 0x80 | (point & 0x3FU);
    return 3;
  }
  if (point <= kMaxCodePoint) {
    o[0] = 0xF0 | (point >> 18U);
    o[1] = 0x80 | ((point >> 12U) & 0x3FU);
    o[2] = 0x80 | ((point >> 6U) & 0x3FU);
    o[3] = 0x80 | (point & 0x3FU);
    return 4;
  }
  return kIllegal;
}

struct Storage {
  std::uint64_t locale = 1;  // the one locale handle: never 0, which means failure
  std::lconv conventions{};
  char dot[2] = ".";    // NOLINT(modernize-avoid-c-arrays)
  char empty[1] = "";   // NOLINT(modernize-avoid-c-arrays)
  char cName[2] = "C";  // NOLINT(modernize-avoid-c-arrays)
};

Storage& storage() {
  static Storage shared;
  return shared;
}

}  // namespace

void installLocale(Runtime& r) {
  auto& s = storage();
  s.conventions.decimal_point = s.dot;
  s.conventions.thousands_sep = s.empty;
  s.conventions.grouping = s.empty;
  auto handle = reinterpret_cast<std::uint64_t>(&s.locale);
  r.function("newlocale", [handle](Call& c) { c.returns(handle); });
  r.function("freelocale", [](Call&) {});
  r.function("uselocale", [handle](Call& c) { c.returns(handle); });
  r.function("setlocale", [](Call& c) { c.returns(storage().cName); });
  r.function("localeconv", [](Call& c) { c.returns(&storage().conventions); });
  r.function("__ctype_get_mb_cur_max", [](Call& c) { c.returns(kMaxUtf8Bytes); });

  r.function("strcoll_l", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::strcmp(c.text(0), c.text(1))));
  });
  r.function("strxfrm_l", [](Call& c) {
    auto length = std::strlen(c.text(1));
    if (length < c.u64(2)) std::memcpy(c.pointer<char>(0), c.text(1), length + 1);
    c.returns(length);
  });
  r.function("wcscoll_l", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(
        std::wcscmp(c.pointer<const wchar_t>(0), c.pointer<const wchar_t>(1))));
  });
  r.function("wcsxfrm_l", [](Call& c) {
    auto length = std::wcslen(c.pointer<const wchar_t>(1));
    if (length < c.u64(2))
      std::wmemcpy(c.pointer<wchar_t>(0), c.pointer<const wchar_t>(1), length + 1);
    c.returns(length);
  });
  r.function("strtold_l",
             [](Call& c) { c.returnsDouble(std::strtod(c.text(0), c.pointer<char*>(1))); });
  r.function("strtold",
             [](Call& c) { c.returnsDouble(std::strtod(c.text(0), c.pointer<char*>(1))); });

  // wide character classes of the C locale: ASCII only
  auto ascii = [](std::uint32_t point, int (*test)(int)) {
    return point < 0x80 && test(static_cast<int>(point)) != 0;
  };
  struct Class {
    const char* name;
    int (*test)(int);
  };
  for (auto [name, test] :
       {Class{"iswalpha_l", isalpha}, Class{"iswblank_l", isblank}, Class{"iswcntrl_l", iscntrl},
        Class{"iswdigit_l", isdigit}, Class{"iswlower_l", islower}, Class{"iswprint_l", isprint},
        Class{"iswpunct_l", ispunct}, Class{"iswspace_l", isspace}, Class{"iswupper_l", isupper},
        Class{"iswxdigit_l", isxdigit}}) {
    r.function(name,
               [ascii, test = test](Call& c) { c.returns(std::uint64_t{ascii(c.u32(0), test)}); });
  }
  r.function("towlower_l", [](Call& c) {
    auto p = c.u32(0);
    c.returns(std::uint64_t{p < 0x80 ? static_cast<std::uint32_t>(std::tolower(static_cast<int>(p)))
                                     : p});
  });
  r.function("towupper_l", [](Call& c) {
    auto p = c.u32(0);
    c.returns(std::uint64_t{p < 0x80 ? static_cast<std::uint32_t>(std::toupper(static_cast<int>(p)))
                                     : p});
  });
  r.function("btowc", [](Call& c) {
    auto b = c.i32(0);
    c.returns(b >= 0 && b < 0x80 ? static_cast<std::uint64_t>(b)
                                 : static_cast<std::uint64_t>(0xFFFFFFFFU));
  });
  r.function("wctob", [](Call& c) {
    auto p = c.u32(0);
    c.returns(p < 0x80 ? std::uint64_t{p} : static_cast<std::uint64_t>(-1));
  });

  // UTF-8 conversions (the mbstate_t is never needed: a character is never split across calls here)
  r.function("mbrtowc", [](Call& c) {
    if (c.u64(1) == 0) {
      c.returns(std::uint64_t{0});
      return;
    }
    auto d = decode(c.pointer<const unsigned char>(1), c.u64(2));
    if (d.length != kIllegal && d.length != kIncomplete && c.u64(0) != 0)
      *c.pointer<std::uint32_t>(0) = d.point;
    if (d.length == kIllegal) errno = EILSEQ;
    c.returns(d.length);
  });
  r.function("mbrlen", [](Call& c) {
    auto d = decode(c.pointer<const unsigned char>(0), c.u64(1));
    c.returns(d.length);
  });
  r.function("mbtowc", [](Call& c) {
    if (c.u64(1) == 0) {
      c.returns(std::uint64_t{0});
      return;
    }
    auto d = decode(c.pointer<const unsigned char>(1), c.u64(2));
    if (d.length == kIllegal || d.length == kIncomplete) {
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    if (c.u64(0) != 0) *c.pointer<std::uint32_t>(0) = d.point;
    c.returns(d.length);
  });
  r.function("wcrtomb", [](Call& c) {
    char scratch[4];  // NOLINT(modernize-avoid-c-arrays)
    char* out = c.u64(0) != 0 ? c.pointer<char>(0) : scratch;
    auto length = encode(c.u32(1), out);
    if (length == kIllegal) errno = EILSEQ;
    c.returns(length);
  });
  // (dst, &src, nms, len, state): at most nms bytes of src, at most len wide characters
  r.function("mbsnrtowcs", [](Call& c) {
    auto** source = c.pointer<const unsigned char*>(1);
    const unsigned char* s = *source;
    auto limit = c.u64(2);
    std::uint64_t written = 0;
    std::uint64_t used = 0;
    while (c.u64(0) == 0 || written < c.u64(3)) {
      auto d = decode(s + used, limit - used);
      if (d.length == kIllegal) {
        errno = EILSEQ;
        c.returns(kIllegal);
        return;
      }
      if (d.length == kIncomplete) break;
      if (d.length == 0) {
        if (c.u64(0) != 0) {
          c.pointer<std::uint32_t>(0)[written] = 0;
          *source = nullptr;
        }
        c.returns(written);
        return;
      }
      if (c.u64(0) != 0) c.pointer<std::uint32_t>(0)[written] = d.point;
      ++written;
      used += d.length;
    }
    if (c.u64(0) != 0) *source = s + used;
    c.returns(written);
  });
  r.function("mbsrtowcs", [](Call& c) {
    auto** source = c.pointer<const unsigned char*>(1);
    const unsigned char* s = *source;
    std::uint64_t written = 0;
    std::uint64_t used = 0;
    while (c.u64(0) == 0 || written < c.u64(2)) {
      auto d = decode(s + used, kMaxUtf8Bytes);
      if (d.length == kIllegal || d.length == kIncomplete) {
        errno = EILSEQ;
        c.returns(kIllegal);
        return;
      }
      if (d.length == 0) {
        if (c.u64(0) != 0) {
          c.pointer<std::uint32_t>(0)[written] = 0;
          *source = nullptr;
        }
        c.returns(written);
        return;
      }
      if (c.u64(0) != 0) c.pointer<std::uint32_t>(0)[written] = d.point;
      ++written;
      used += d.length;
    }
    *source = s + used;
    c.returns(written);
  });
  // (dst, &src, nwc, len, state): at most nwc wide characters of src, at most len bytes
  r.function("wcsnrtombs", [](Call& c) {
    auto** source = c.pointer<const std::uint32_t*>(1);
    const std::uint32_t* s = *source;
    std::uint64_t bytes = 0;
    for (std::uint64_t i = 0; i < c.u64(2); ++i) {
      char piece[4];  // NOLINT(modernize-avoid-c-arrays)
      auto length = encode(s[i], piece);
      if (length == kIllegal) {
        errno = EILSEQ;
        c.returns(kIllegal);
        return;
      }
      if (c.u64(0) != 0 && bytes + length > c.u64(3)) {
        *source = s + i;
        c.returns(bytes);
        return;
      }
      if (c.u64(0) != 0) std::memcpy(c.pointer<char>(0) + bytes, piece, length);
      if (s[i] == 0) {
        if (c.u64(0) != 0) *source = nullptr;
        c.returns(bytes);
        return;
      }
      bytes += length;
    }
    if (c.u64(0) != 0) *source = s + c.u64(2);
    c.returns(bytes);
  });

  // strftime of the C locale: the host's, with the host in the C locale
  r.function("strftime", [](Call& c) {
    c.returns(std::strftime(c.pointer<char>(0), c.u64(1), c.text(2), c.pointer<const std::tm>(3)));
  });
  r.function("strftime_l", [](Call& c) {
    c.returns(std::strftime(c.pointer<char>(0), c.u64(1), c.text(2), c.pointer<const std::tm>(3)));
  });
}

}  // namespace rr3::engine::libc
