#include "engine/runtime/Runtime.h"

#include <array>
#include <bit>
#include <cstring>

namespace rr3::engine {

double Call::d(int index) const { return std::bit_cast<double>(registers_.v(index)); }

float Call::f(int index) const {
  return std::bit_cast<float>(static_cast<std::uint32_t>(registers_.v(index)));
}

void Call::returnsDouble(double value) { registers_.setV(0, std::bit_cast<std::uint64_t>(value)); }

void Call::returnsFloat(float value) { registers_.setV(0, std::bit_cast<std::uint32_t>(value)); }

Runtime::Runtime(platform::Memory& memory) : memory_(memory) {
  thunksSize_ = std::size_t{kMaxThunks} * 2 * sizeof(std::uint32_t);
  thunks_ = memory_.allocate(thunksSize_);
  // every thunk is written now, so the region never changes once it runs
  for (std::uint32_t n = 0; n < kMaxThunks; ++n) {
    const std::array<std::uint32_t, 2> code = {svcInstruction(n), kRetInstruction};
    // NOLINTNEXTLINE(performance-no-int-to-ptr): guest addresses are host addresses
    std::memcpy(reinterpret_cast<void*>(thunks_ + n * sizeof(code)), code.data(), sizeof(code));
  }
  memory_.protect(thunks_, thunksSize_, platform::Access::ReadExecute);
}

Runtime::~Runtime() { memory_.release(thunks_, thunksSize_); }

void Runtime::function(const std::string& name, HostFunction host) {
  std::lock_guard guard(lock_);
  functions_[name] = std::move(host);
}

void Runtime::variable(const std::string& name, std::uintptr_t address) {
  std::lock_guard guard(lock_);
  variables_[name] = address;
}

std::uint32_t Runtime::thunkOf(const std::string& name) {
  auto known = thunkByName_.find(name);
  if (known != thunkByName_.end()) {
    return known->second;
  }
  auto number = static_cast<std::uint32_t>(names_.size());
  names_.push_back(name);
  auto host = functions_.find(name);
  handlers_.push_back(host == functions_.end() ? nullptr : &host->second);
  (*fast_)[number].store(handlers_.back(), std::memory_order_release);
  thunkByName_[name] = number;
  return number;
}

std::uintptr_t Runtime::resolve(const std::string& name) {
  std::lock_guard guard(lock_);
  auto variable = variables_.find(name);
  if (variable != variables_.end()) {
    return variable->second;
  }
  if (names_.size() >= kMaxThunks && thunkByName_.count(name) == 0) {
    return 0;
  }
  return thunks_ + std::uintptr_t{thunkOf(name)} * 2 * sizeof(std::uint32_t);
}

void Runtime::svc(std::uint32_t number, Registers& registers) {
  if (!trace_ && number < kMaxThunks) {
    if (const auto* fast = (*fast_)[number].load(std::memory_order_acquire)) {
      Call call(registers);
      (*fast)(call);
      return;
    }
  }
  const HostFunction* host = nullptr;
  std::string name;
  {
    std::lock_guard guard(lock_);
    if (number < handlers_.size()) {
      host = handlers_[number];
      name = names_[number];
      if (host == nullptr) {
        // registered after the library was loaded (dlopen, GLES once a window exists)
        auto late = functions_.find(name);
        if (late != functions_.end()) {
          handlers_[number] = &late->second;
          host = &late->second;
          (*fast_)[number].store(host, std::memory_order_release);
        }
      }
    }
  }
  if (trace_) {
    trace_(name);
  }
  if (host == nullptr) {
    {
      std::lock_guard guard(lock_);
      if (!name.empty() && missingSeen_.insert(name).second) {
        missing_.push_back(name);
      }
    }
    registers.stop("the game called " + (name.empty() ? "svc " + std::to_string(number) : name) +
                   ", which the engine does not provide yet");
    return;
  }
  Call call(registers);
  (*host)(call);
}

bool Runtime::provides(const std::string& name) const {
  std::lock_guard guard(lock_);
  return functions_.count(name) != 0 || variables_.count(name) != 0;
}

bool Runtime::invoke(const std::string& name, Registers& registers) {
  const HostFunction* host = nullptr;
  {
    std::lock_guard guard(lock_);
    auto found = functions_.find(name);
    if (found == functions_.end()) {
      return false;
    }
    host = &found->second;
  }
  Call call(registers);
  (*host)(call);
  return true;
}

std::vector<std::string> Runtime::missingCalls() const {
  std::lock_guard guard(lock_);
  return missing_;
}

}  // namespace rr3::engine
