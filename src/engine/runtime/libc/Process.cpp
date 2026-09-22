// The process as an Android app sees it, and anonymous memory mappings.
#include <algorithm>
#include <cerrno>
#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// an Android app's process: its own id, and the user id the system gives an installed app
constexpr std::uint64_t kProcessId = 4242;
constexpr std::uint64_t kAppUserId = 10123;
constexpr std::int64_t kAnonymous = -1;      // mmap's file descriptor for memory without a file
constexpr std::uint64_t kNoSystemCall = 38;  // ENOSYS
constexpr std::uint64_t kPermission = 1;     // EPERM
constexpr std::uint64_t kFailed = static_cast<std::uint64_t>(-1);

platform::Access accessOf(std::uint32_t protection) {
  constexpr std::uint32_t read = 1;
  constexpr std::uint32_t write = 2;
  constexpr std::uint32_t execute = 4;
  if ((protection & execute) != 0) {
    return (protection & write) != 0 ? platform::Access::ReadWriteExecute
                                     : platform::Access::ReadExecute;
  }
  if ((protection & write) != 0) return platform::Access::ReadWrite;
  return (protection & read) != 0 ? platform::Access::Read : platform::Access::None;
}

void fail(Call& c, std::uint64_t error) {
  errno = static_cast<int>(error);
  c.returns(kFailed);
}

}  // namespace

void installProcess(Runtime& r, platform::Memory& memory) {
  r.function("getpid", [](Call& c) { c.returns(kProcessId); });
  for (const char* name : {"getuid", "geteuid", "getgid", "getegid"}) {
    r.function(name, [](Call& c) { c.returns(kAppUserId); });
  }
  r.function("prctl", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("sched_setaffinity", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("mlock", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("madvise", [](Call& c) { c.returns(std::uint64_t{0}); });
  // an app cannot trace, fork or run programs on a phone either
  r.function("ptrace", [](Call& c) { fail(c, kPermission); });
  r.function("fork", [](Call& c) { fail(c, kNoSystemCall); });
  r.function("execl", [](Call& c) { fail(c, kNoSystemCall); });
  r.function("waitpid", [](Call& c) { fail(c, kNoSystemCall); });
  r.function("kill", [](Call& c) {
    if (c.u64(0) == kProcessId) {
      c.stop("the game sent itself signal " + std::to_string(c.i32(1)));
      return;
    }
    fail(c, kPermission);
  });
  r.function("raise",
             [](Call& c) { c.stop("the game raised signal " + std::to_string(c.i32(0))); });
  r.function("exit",
             [](Call& c) { c.stop("the game exited with code " + std::to_string(c.i32(0))); });

  // mmap(address, length, protection, flags, fd, offset): anonymous memory only
  r.function("mmap", [&memory](Call& c) {
    if (c.i64(4) != kAnonymous) {
      c.stop("the game mapped a file, which the engine does not provide yet");
      return;
    }
    auto address = memory.allocate(c.u64(1));
    if (address == 0) {
      fail(c, ENOMEM);
      return;
    }
    memory.protect(address, c.u64(1), accessOf(c.u32(2)));
    c.returns(address);
  });
  r.function("munmap", [&memory](Call& c) {
    memory.release(c.u64(0), c.u64(1));
    c.returns(std::uint64_t{0});
  });
  r.function("mprotect", [&memory](Call& c) {
    c.returns(memory.protect(c.u64(0), c.u64(1), accessOf(c.u32(2))) ? 0 : kFailed);
  });
  // mremap(old, old size, new size, flags): a new range with the old bytes
  r.function("mremap", [&memory](Call& c) {
    auto grown = memory.allocate(c.u64(2));
    if (grown == 0) {
      fail(c, ENOMEM);
      return;
    }
    std::memcpy(reinterpret_cast<void*>(grown), reinterpret_cast<const void*>(c.u64(0)),  // NOLINT
                std::min(c.u64(1), c.u64(2)));
    memory.release(c.u64(0), c.u64(1));
    c.returns(grown);
  });
}

}  // namespace rr3::engine::libc
