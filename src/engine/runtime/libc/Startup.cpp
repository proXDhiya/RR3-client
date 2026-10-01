// What a library needs from Android before and around main: exit handlers, the stack protector,
// abort and assert, errno, the CPU's features, system values, properties, the ctype table, logging.
#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <thread>

#include "engine/runtime/libc/Families.h"
#include "engine/runtime/libc/Format.h"

namespace rr3::engine::libc {
namespace {

// getauxval types and the ARM64 features the CPU offers (Linux uapi/asm/hwcap.h)
constexpr std::uint64_t kAtPageSize = 6;
constexpr std::uint64_t kAtHwcap = 16;
// as the reference: fp asimd evtstrm aes pmull sha1 sha2 crc32, no atomics (dynarmic has no LSE)
constexpr std::uint64_t kHwcaps = 0xFF;
constexpr std::uint64_t kPageSize = 4096;

// sysconf names of Android's libc (bionic/libc/include/bits/sysconf.h)
constexpr std::int32_t kScClockTicks = 0x6;
constexpr std::int32_t kScPageSize = 0x27;
constexpr std::int32_t kScPageSizeToo = 0x28;
constexpr std::int32_t kScProcessorsConfigured = 0x60;
constexpr std::int32_t kScProcessorsOnline = 0x61;
constexpr std::int32_t kScPhysicalPages = 0x62;
constexpr std::uint64_t kClockTicks = 100;
constexpr std::uint64_t kPhysicalPages = std::uint64_t{4} * 1024 * 1024 * 1024 / kPageSize;

// Android's ctype table: index c + 1, the flags of bionic's ctype.h
constexpr std::uint8_t kUpper = 0x01;
constexpr std::uint8_t kLower = 0x02;
constexpr std::uint8_t kDigit = 0x04;
constexpr std::uint8_t kSpace = 0x08;
constexpr std::uint8_t kPunct = 0x10;
constexpr std::uint8_t kControl = 0x20;
constexpr std::uint8_t kHex = 0x40;
constexpr std::uint8_t kBlank = 0x80;
constexpr std::size_t kCtypeSize = 257;

// The system properties games read, with the values of a phone of the APK's time.
std::string property(const std::string& name) {
  if (name == "ro.build.version.sdk") return "33";
  if (name == "ro.build.version.release") return "13";
  if (name == "ro.product.cpu.abi") return "arm64-v8a";
  return "";
}

struct Storage {
  std::uint64_t stackGuard = 0x5EC0DEC0FFEE5EC0;
  std::array<std::uint8_t, kCtypeSize> ctype{};
  const std::uint8_t* ctypePointer = nullptr;
  std::array<char*, 1> environment{nullptr};
  char** environ = environment.data();
  std::mutex lock;
  std::string abortMessage;
};

Storage& storage() {
  static Storage shared;
  return shared;
}

void buildCtype(Storage& s) {
  for (int c = 0; c < 256; ++c) {  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    std::uint8_t flags = 0;
    if (c < 128) {  // NOLINT(cppcoreguidelines-avoid-magic-numbers): the C locale is ASCII
      flags |= std::isupper(c) != 0 ? kUpper : 0;
      flags |= std::islower(c) != 0 ? kLower : 0;
      flags |= std::isdigit(c) != 0 ? kDigit : 0;
      flags |= std::isspace(c) != 0 ? kSpace : 0;
      flags |= std::ispunct(c) != 0 ? kPunct : 0;
      flags |= std::iscntrl(c) != 0 ? kControl : 0;
      flags |= (std::isxdigit(c) != 0 && std::isdigit(c) == 0) ? kHex : 0;
      flags |= c == ' ' || c == '\t' ? kBlank : 0;
    }
    s.ctype.at(static_cast<std::size_t>(c) + 1) = flags;
  }
  s.ctypePointer = s.ctype.data();
}

std::uintptr_t address(const void* pointer) { return reinterpret_cast<std::uintptr_t>(pointer); }

}  // namespace

void installStartup(Runtime& r, const LogSink& log) {
  auto& s = storage();
  buildCtype(s);
  r.variable("__stack_chk_guard", address(&s.stackGuard));
  r.variable("_ctype_", reinterpret_cast<std::uintptr_t>(&s.ctypePointer));
  r.variable("environ", reinterpret_cast<std::uintptr_t>(&s.environ));

  r.function("__cxa_atexit", [](Call& c) { c.returns(std::uint64_t{0}); });  // the game never exits
  r.function("__cxa_finalize", [](Call&) {});
  r.function("__register_atfork", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("pthread_atfork", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("__stack_chk_fail",
             [](Call& c) { c.stop("the game's stack protector found its stack damaged"); });
  r.function("android_set_abort_message", [](Call& c) {
    std::lock_guard guard(storage().lock);
    storage().abortMessage = c.text(0) != nullptr ? c.text(0) : "";
  });
  r.function("abort", [](Call& c) {
    std::lock_guard guard(storage().lock);
    c.stop("the game aborted" +
           (storage().abortMessage.empty() ? "" : ": " + storage().abortMessage));
  });
  r.function("__assert2", [](Call& c) {
    c.stop(std::string("the game's assertion failed: ") + c.text(3) + " in " + c.text(2) + " (" +
           c.text(0) + ":" + std::to_string(c.i32(1)) + ")");
  });
  // errno: the host's, thread by thread; Android and Linux share their errno numbers
  r.function("__errno", [](Call& c) { c.returns(&errno); });

  r.function("getauxval", [](Call& c) {
    c.returns(c.u64(0) == kAtHwcap ? kHwcaps : c.u64(0) == kAtPageSize ? kPageSize : 0);
  });
  r.function("getpagesize", [](Call& c) { c.returns(kPageSize); });
  r.function("sysconf", [](Call& c) {
    switch (c.i32(0)) {
      case kScPageSize:
      case kScPageSizeToo:
        c.returns(kPageSize);
        return;
      case kScProcessorsConfigured:
      case kScProcessorsOnline:
        c.returns(std::uint64_t{std::max(1U, std::thread::hardware_concurrency())});
        return;
      case kScClockTicks:
        c.returns(kClockTicks);
        return;
      case kScPhysicalPages:
        c.returns(kPhysicalPages);
        return;
      default:
        c.returns(static_cast<std::uint64_t>(-1));
    }
  });
  r.function("__system_property_get", [](Call& c) {
    auto value = property(c.text(0));
    std::memcpy(c.pointer<char>(1), value.c_str(), value.size() + 1);
    c.returns(value.size());
  });
  r.function("getenv", [](Call& c) { c.returns(std::uint64_t{0}); });

  r.function("__android_log_write", [log](Call& c) {
    log(c.i32(0), c.text(1) != nullptr ? c.text(1) : "", c.text(2) != nullptr ? c.text(2) : "");
    c.returns(std::uint64_t{1});
  });
  r.function("__android_log_print", [log](Call& c) {
    CallArguments args(c, 3);
    log(c.i32(0), c.text(1) != nullptr ? c.text(1) : "", format(c.text(2), args));
    c.returns(std::uint64_t{1});
  });
  r.function("__android_log_vprint", [log](Call& c) {
    VaList args(c.u64(3));
    log(c.i32(0), c.text(1) != nullptr ? c.text(1) : "", format(c.text(2), args));
    c.returns(std::uint64_t{1});
  });
}

}  // namespace rr3::engine::libc
