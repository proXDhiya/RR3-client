// The guest CPU: runs the game's ARM64 functions on the host. Guest and host addresses are the
// same. A function the game imports is a thunk "svc #n; ret", and svc n goes to the handler.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "platform/Memory.h"

namespace rr3::engine {

// What the handler of an svc reads and changes: the guest's registers.
class Registers {
 public:
  virtual ~Registers() = default;
  virtual std::uint64_t x(int index) const = 0;
  virtual void setX(int index, std::uint64_t value) = 0;
  virtual std::uint64_t pc() const = 0;
  // The low 64 bits of vector register v<index>: d<index> (a double) or s<index> (a float).
  virtual std::uint64_t v(int index) const = 0;
  virtual void setV(int index, std::uint64_t low) = 0;
  virtual std::uint64_t sp() const = 0;
  virtual void setSp(std::uint64_t value) = 0;
  // Ends the guest call with this reason (an import the engine does not provide, a bad argument).
  virtual void stop(const std::string& reason) = 0;
  // Calls a guest function from inside a host function (pthread_once, qsort's comparator) and
  // answers its x0, or nothing when it stopped. It runs on the same thread, below the caller's
  // stack.
  virtual std::optional<std::uint64_t> callGuest(std::uintptr_t function,
                                                 std::span<const std::uint64_t> arguments) = 0;
};

class SvcHandler {
 public:
  virtual ~SvcHandler() = default;
  virtual void svc(std::uint32_t number, Registers& registers) = 0;
};

// One guest thread's CPU.
class Cpu {
 public:
  virtual ~Cpu() = default;
  // Calls the guest function with up to 8 integer arguments on this stack and answers x0, or
  // nothing when the guest stopped on an error (see error()).
  virtual std::optional<std::uint64_t> call(std::uintptr_t function,
                                            std::span<const std::uint64_t> arguments,
                                            std::uintptr_t stackTop) = 0;
  // The same, with float arguments too: their bits go in v0 to v7, in order.
  virtual std::optional<std::uint64_t> call(std::uintptr_t function,
                                            std::span<const std::uint64_t> arguments,
                                            std::span<const std::uint64_t> vectors,
                                            std::uintptr_t stackTop) = 0;
  virtual const std::string& error() const = 0;
  // The thread pointer (TPIDR_EL0) the game reads its thread-local data from.
  virtual void setThreadPointer(std::uint64_t value) = 0;
};

// The svc number that ends a call: the return address of every call holds "svc #kReturn".
inline constexpr std::uint32_t kReturn = 0xFFFF;

// A CPU on the dynarmic JIT. The handler and the memory outlive it.
std::unique_ptr<Cpu> dynarmicCpu(SvcHandler& handler, platform::Memory& memory);

// The ARM64 instruction "svc #number".
constexpr std::uint32_t svcInstruction(std::uint32_t number) {
  return 0xD4000001U | (number << 5U);
}
inline constexpr std::uint32_t kRetInstruction = 0xD65F03C0U;

}  // namespace rr3::engine
