// Signals. The engine never delivers a signal to the game, so a handler is kept and never runs.
// A signal set is Android's sigset_t on ARM64: one 64-bit word, bit n - 1 for signal n.
#include <cerrno>
#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr std::int32_t kSignals = 64;
constexpr std::size_t kSigactionSize = 32;  // Android's struct sigaction on ARM64

std::uint64_t bit(std::int32_t signal) {
  return std::uint64_t{1} << static_cast<unsigned>(signal - 1);
}

bool valid(std::int32_t signal) { return signal >= 1 && signal <= kSignals; }

}  // namespace

void installSignals(Runtime& r) {
  r.function("sigfillset", [](Call& c) {
    *c.pointer<std::uint64_t>(0) = ~std::uint64_t{0};
    c.returns(std::uint64_t{0});
  });
  r.function("sigemptyset", [](Call& c) {
    *c.pointer<std::uint64_t>(0) = 0;
    c.returns(std::uint64_t{0});
  });
  r.function("sigaddset", [](Call& c) {
    if (!valid(c.i32(1))) {
      errno = EINVAL;
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    *c.pointer<std::uint64_t>(0) |= bit(c.i32(1));
    c.returns(std::uint64_t{0});
  });
  r.function("sigdelset", [](Call& c) {
    if (!valid(c.i32(1))) {
      errno = EINVAL;
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    *c.pointer<std::uint64_t>(0) &= ~bit(c.i32(1));
    c.returns(std::uint64_t{0});
  });
  r.function("sigismember", [](Call& c) {
    c.returns(
        std::uint64_t{valid(c.i32(1)) && (*c.pointer<std::uint64_t>(0) & bit(c.i32(1))) != 0});
  });
  // the old mask is empty, the new one is kept nowhere: no signal ever arrives
  r.function("sigprocmask", [](Call& c) {
    if (c.u64(2) != 0) *c.pointer<std::uint64_t>(2) = 0;
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_sigmask", [](Call& c) {
    if (c.u64(2) != 0) *c.pointer<std::uint64_t>(2) = 0;
    c.returns(std::uint64_t{0});
  });
  r.function("sigaction", [](Call& c) {
    if (c.u64(2) != 0) std::memset(c.pointer<void>(2), 0, kSigactionSize);
    c.returns(std::uint64_t{0});
  });
  r.function("signal", [](Call& c) { c.returns(std::uint64_t{0}); });  // SIG_DFL before
}

}  // namespace rr3::engine::libc
