// Clocks, sleeps and calendar time. The clocks are the C++ standard ones, so no system call is
// made; the calendar functions are the host C library's, whose struct tm is Android's too.
#include <chrono>
#include <cstring>
#include <ctime>
#include <thread>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// clock ids (Linux uapi/linux/time.h)
constexpr std::int32_t kRealtime = 0;
constexpr std::int32_t kRealtimeCoarse = 5;

struct Timespec {
  std::int64_t seconds;
  std::int64_t nanoseconds;
};

template <typename Clock>
Timespec now() {
  auto since =
      std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch());
  constexpr std::int64_t billion = 1'000'000'000;
  return {since.count() / billion, since.count() % billion};
}

void write(std::uint64_t address, Timespec value) {
  std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));  // NOLINT
}

Timespec read(std::uint64_t address) {
  Timespec value{};
  std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));  // NOLINT
  return value;
}

std::int64_t timezoneOffset = 0;

}  // namespace

void installTime(Runtime& r) {
  r.variable("timezone", reinterpret_cast<std::uintptr_t>(&timezoneOffset));
  r.function("clock_gettime", [](Call& c) {
    auto id = c.i32(0);
    write(c.u64(1), id == kRealtime || id == kRealtimeCoarse ? now<std::chrono::system_clock>()
                                                             : now<std::chrono::steady_clock>());
    c.returns(std::uint64_t{0});
  });
  r.function("gettimeofday", [](Call& c) {
    if (c.u64(0) != 0) {
      auto t = now<std::chrono::system_clock>();
      write(c.u64(0), {t.seconds, t.nanoseconds / 1000});
    }
    c.returns(std::uint64_t{0});
  });
  r.function("time", [](Call& c) {
    auto seconds = static_cast<std::uint64_t>(now<std::chrono::system_clock>().seconds);
    if (c.u64(0) != 0) {
      *c.pointer<std::uint64_t>(0) = seconds;
    }
    c.returns(seconds);
  });
  r.function("difftime",
             [](Call& c) { c.returnsDouble(static_cast<double>(c.i64(0) - c.i64(1))); });
  r.function("nanosleep", [](Call& c) {
    auto t = read(c.u64(0));
    std::this_thread::sleep_for(std::chrono::seconds(t.seconds) +
                                std::chrono::nanoseconds(t.nanoseconds));
    c.returns(std::uint64_t{0});
  });
  r.function("usleep", [](Call& c) {
    std::this_thread::sleep_for(std::chrono::microseconds(c.u32(0)));
    c.returns(std::uint64_t{0});
  });
  r.function("sleep", [](Call& c) {
    std::this_thread::sleep_for(std::chrono::seconds(c.u32(0)));
    c.returns(std::uint64_t{0});
  });
  r.function("localtime_r", [](Call& c) {
    c.returns(localtime_r(c.pointer<const std::time_t>(0), c.pointer<std::tm>(1)));
  });
  r.function("gmtime_r", [](Call& c) {
    c.returns(gmtime_r(c.pointer<const std::time_t>(0), c.pointer<std::tm>(1)));
  });
  r.function("localtime", [](Call& c) {
    thread_local std::tm out{};
    c.returns(localtime_r(c.pointer<const std::time_t>(0), &out));
  });
  r.function("gmtime", [](Call& c) {
    thread_local std::tm out{};
    c.returns(gmtime_r(c.pointer<const std::time_t>(0), &out));
  });
  r.function("mktime", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(std::mktime(c.pointer<std::tm>(0))));
  });
}

}  // namespace rr3::engine::libc
