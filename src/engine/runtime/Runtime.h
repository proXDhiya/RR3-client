// The guest's view of the system: every function and variable the game's libraries import from
// Android (libc, libm, libdl, liblog, GLES...) is a host function or a host variable here. An
// imported function is a thunk "svc #n; ret"; svc n runs its host function.
#pragma once

#include <cstdint>
#include <array>
#include <atomic>
#include <memory>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "engine/cpu/Cpu.h"
#include "platform/Memory.h"

namespace rr3::engine {

// The arguments and result of a host function, in the ARM64 calling convention: integers and
// pointers in x0-x7, doubles and floats in v0-v7.
class Call {
 public:
  explicit Call(Registers& registers) : registers_(registers) {}

  std::uint64_t u64(int index) const { return registers_.x(index); }
  std::int64_t i64(int index) const { return static_cast<std::int64_t>(registers_.x(index)); }
  std::int32_t i32(int index) const { return static_cast<std::int32_t>(registers_.x(index)); }
  std::uint32_t u32(int index) const { return static_cast<std::uint32_t>(registers_.x(index)); }
  template <typename T>
  T* pointer(int index) const {
    return reinterpret_cast<T*>(registers_.x(index));  // NOLINT(performance-no-int-to-ptr)
  }
  const char* text(int index) const { return pointer<const char>(index); }
  double d(int index) const;
  float f(int index) const;

  void returns(std::uint64_t value) { registers_.setX(0, value); }
  void returns(const void* pointer) { returns(reinterpret_cast<std::uint64_t>(pointer)); }
  void returnsDouble(double value);
  void returnsFloat(float value);
  void stop(const std::string& reason) { registers_.stop(reason); }
  std::optional<std::uint64_t> callGuest(std::uintptr_t function,
                                         std::initializer_list<std::uint64_t> arguments) {
    std::vector<std::uint64_t> values(arguments);
    return registers_.callGuest(function, values);
  }
  Registers& registers() { return registers_; }

 private:
  Registers& registers_;
};

using HostFunction = std::function<void(Call&)>;

class Runtime final : public SvcHandler {
 public:
  explicit Runtime(platform::Memory& memory);
  ~Runtime() override;
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;

  void function(const std::string& name, HostFunction host);
  void variable(const std::string& name, std::uintptr_t address);

  // The address a library's import of this name points to. A name the runtime does not provide
  // still gets a thunk: calling it stops the guest with the name, so a library always loads.
  std::uintptr_t resolve(const std::string& name);

  // Whether the runtime has a host function or a variable of this name.
  bool provides(const std::string& name) const;

  void svc(std::uint32_t number, Registers& registers) override;

  // Runs the host function of this name with these registers, as a guest call would; false when
  // the runtime does not provide it.
  bool invoke(const std::string& name, Registers& registers);

  // Every call of an import, by name, as it is made: a diagnostic for the logs. Empty: no trace.
  void trace(std::function<void(const std::string&)> sink) { trace_ = std::move(sink); }

  // The names the game called that the runtime does not provide, in the order of their first call.
  std::vector<std::string> missingCalls() const;

  // The largest number of imports: the thunks fill one region.
  static constexpr std::uint32_t kMaxThunks = 8192;

 private:
  std::uint32_t thunkOf(const std::string& name);

  platform::Memory& memory_;
  std::uintptr_t thunks_ = 0;
  std::size_t thunksSize_ = 0;
  mutable std::mutex lock_;
  std::map<std::string, HostFunction> functions_;
  std::map<std::string, std::uintptr_t> variables_;
  std::map<std::string, std::uint32_t> thunkByName_;
  std::vector<std::string> names_;             // by thunk number
  std::vector<const HostFunction*> handlers_;  // by thunk number, null when missing
  // the same, read without the lock on every call (the hot path: thousands of calls a frame)
  std::unique_ptr<std::array<std::atomic<const HostFunction*>, kMaxThunks>> fast_ =
      std::make_unique<std::array<std::atomic<const HostFunction*>, kMaxThunks>>();
  std::vector<std::string> missing_;
  std::set<std::string> missingSeen_;
  std::function<void(const std::string&)> trace_;
};

}  // namespace rr3::engine
