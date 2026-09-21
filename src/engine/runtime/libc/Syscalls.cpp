// syscall(): the Linux system calls Android's C++ library makes directly. ARM64 numbers
// (include/uapi/asm-generic/unistd.h). A futex is a host wait queue kept by the guest's address.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr std::uint64_t kFutex = 98;
constexpr std::uint64_t kClockGettime = 113;
constexpr std::uint64_t kGettid = 178;
constexpr std::uint64_t kGetrandom = 278;

constexpr std::uint32_t kFutexWait = 0;
constexpr std::uint32_t kFutexWake = 1;
constexpr std::uint32_t kFutexWaitBitset = 9;
constexpr std::uint32_t kFutexWakeBitset = 10;
constexpr std::uint32_t kFutexCommand = 0x7F;  // without FUTEX_PRIVATE_FLAG and the clock flag
constexpr std::uint64_t kTryAgain = 11;        // EAGAIN
constexpr std::uint64_t kTimedOut = 110;       // ETIMEDOUT

struct Queue {
  std::condition_variable changed;
  std::uint64_t wakes = 0;
  int waiting = 0;
};

struct Futexes {
  std::mutex lock;
  std::map<std::uint64_t, Queue> queues;
};

Futexes& futexes() {
  static Futexes shared;
  return shared;
}

// a syscall answers -errno as the kernel does; the libc wrapper sets errno and answers -1
void fail(Call& c, std::uint64_t error) {
  errno = static_cast<int>(error);
  c.returns(static_cast<std::uint64_t>(-1));
}

void futex(Call& c) {
  auto address = c.u64(1);
  auto command = c.u32(2) & kFutexCommand;
  auto& f = futexes();
  if (command == kFutexWait || command == kFutexWaitBitset) {
    std::unique_lock guard(f.lock);
    std::uint32_t current = 0;
    std::memcpy(&current, reinterpret_cast<const void*>(address), sizeof(current));  // NOLINT
    if (current != c.u32(3)) {
      fail(c, kTryAgain);
      return;
    }
    auto& queue = f.queues[address];
    auto seen = queue.wakes;
    ++queue.waiting;
    auto woken = [&] { return queue.wakes != seen; };
    bool signalled = true;
    if (c.u64(4) == 0) {
      queue.changed.wait(guard, woken);
    } else {
      // a relative timeout for FUTEX_WAIT, an absolute one for FUTEX_WAIT_BITSET
      std::int64_t seconds = 0;
      std::int64_t nanoseconds = 0;
      std::memcpy(&seconds, reinterpret_cast<const void*>(c.u64(4)), 8);          // NOLINT
      std::memcpy(&nanoseconds, reinterpret_cast<const void*>(c.u64(4) + 8), 8);  // NOLINT
      auto span = std::chrono::seconds(seconds) + std::chrono::nanoseconds(nanoseconds);
      if (command == kFutexWait) {
        signalled = queue.changed.wait_for(guard, span, woken);
      } else {
        auto now = std::chrono::steady_clock::now().time_since_epoch();
        signalled = queue.changed.wait_for(guard, span - now, woken);
      }
    }
    --queue.waiting;
    if (!signalled) {
      fail(c, kTimedOut);
      return;
    }
    c.returns(std::uint64_t{0});
    return;
  }
  if (command == kFutexWake || command == kFutexWakeBitset) {
    std::lock_guard guard(f.lock);
    auto found = f.queues.find(address);
    if (found == f.queues.end() || found->second.waiting == 0) {
      c.returns(std::uint64_t{0});
      return;
    }
    ++found->second.wakes;
    auto count = static_cast<int>(std::min<std::uint64_t>(c.u32(3), found->second.waiting));
    found->second.changed.notify_all();
    c.returns(static_cast<std::uint64_t>(count));
    return;
  }
  c.stop("futex command " + std::to_string(command) + " is not provided");
}

}  // namespace

void installSyscalls(Runtime& r) {
  r.function("syscall", [](Call& c) {
    switch (c.u64(0)) {
      case kFutex:
        futex(c);
        return;
      case kGettid: {
        static std::atomic<std::uint64_t> next{1000};
        thread_local std::uint64_t id = next++;
        c.returns(id);
        return;
      }
      case kGetrandom: {
        static std::mutex lock;
        static std::random_device device;
        std::lock_guard guard(lock);
        auto* bytes = c.pointer<std::uint8_t>(1);
        for (std::uint64_t i = 0; i < c.u64(2); ++i) {
          bytes[i] = static_cast<std::uint8_t>(device());
        }
        c.returns(c.u64(2));
        return;
      }
      case kClockGettime:
        c.stop("syscall clock_gettime: use the clock family");
        return;
      default:
        c.stop("the game made system call " + std::to_string(c.u64(0)) +
               ", which the engine does not provide yet");
    }
  });
}

}  // namespace rr3::engine::libc
