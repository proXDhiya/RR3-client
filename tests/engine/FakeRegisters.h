// Registers a test sets and reads, as the guest's CPU would around a call into the runtime.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "engine/cpu/Cpu.h"

namespace rr3::engine {

class FakeRegisters final : public Registers {
 public:
  std::uint64_t x(int i) const override { return xs.at(static_cast<std::size_t>(i)); }
  void setX(int i, std::uint64_t value) override { xs.at(static_cast<std::size_t>(i)) = value; }
  std::uint64_t pc() const override { return 0; }
  std::uint64_t v(int i) const override { return vs.at(static_cast<std::size_t>(i)); }
  void setV(int i, std::uint64_t value) override { vs.at(static_cast<std::size_t>(i)) = value; }
  std::uint64_t sp() const override {
    return stackPointer != 0 ? stackPointer : reinterpret_cast<std::uint64_t>(stack.data());
  }
  void setSp(std::uint64_t value) override { stackPointer = value; }
  void stop(const std::string& reason) override { stopped = reason; }
  std::optional<std::uint64_t> callGuest(std::uintptr_t, std::span<const std::uint64_t>) override {
    return std::nullopt;
  }
  template <typename... T>
  void arguments(T... values) {
    std::size_t i = 0;
    ((xs.at(i++) = static_cast<std::uint64_t>(values)), ...);
  }
  std::array<std::uint64_t, 31> xs{};
  std::array<std::uint64_t, 32> vs{};
  std::array<std::uint64_t, 16> stack{};
  std::string stopped;
  std::uint64_t stackPointer = 0;
};

}  // namespace rr3::engine
