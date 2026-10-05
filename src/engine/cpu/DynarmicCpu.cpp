#include <algorithm>
#include <dynarmic/interface/A64/a64.h>
#include <dynarmic/interface/A64/config.h>
#include <dynarmic/interface/exclusive_monitor.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#include "engine/cpu/Cpu.h"

namespace rr3::engine {
namespace {

// Addresses below this are never mapped: a read there is a null pointer of the game.
constexpr std::uint64_t kLowestAddress = 0x10000;
constexpr std::size_t kCodeCache = std::size_t{64} * 1024 * 1024;
constexpr std::uint64_t kTicks = 1ULL << 40U;
constexpr std::uint32_t kDczid = 4;               // 64-byte DC ZVA blocks
constexpr std::uint32_t kCtr = 0x8444C004;        // cache line sizes of a phone's cores
constexpr std::uint64_t kCounterHz = 19'200'000;  // the timer frequency of phones
constexpr int kMaxArguments = 8;
constexpr int kLinkRegister = 30;
// "mrs xT, <register>" without its target register, and what they read
constexpr std::uint32_t kRegisterMask = 31;
constexpr int kZeroRegister = 31;
constexpr std::uint32_t kReadVirtualCounter = 0xD53BE040;    // cntvct_el0
constexpr std::uint32_t kReadPhysicalCounter = 0xD53BE020;   // cntpct_el0
constexpr std::uint32_t kReadCounterFrequency = 0xD53BE000;  // cntfrq_el0
constexpr std::uint32_t kReadMainId = 0xD5380000;            // midr_el1
constexpr std::uint64_t kMainId = 0x410FD083;                // an ARM Cortex-A72, as phones had
// what a nested call leaves free below the caller's stack pointer
constexpr std::uint64_t kRedZone = 512;

// a 128-bit value for the guest's 16-byte exclusive stores (a GCC and Clang extension)
__extension__ using Uint128 = unsigned __int128;

Dynarmic::ExclusiveMonitor& monitor() {
  static Dynarmic::ExclusiveMonitor shared(1024);  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  return shared;
}

class DynarmicCpu final : public Cpu, private Dynarmic::A64::UserCallbacks, private Registers {
 public:
  DynarmicCpu(SvcHandler& handler, platform::Memory& memory) : handler_(handler), memory_(memory) {
    // the return address of every call: one instruction that hands control back
    trampoline_ = memory_.allocate(memory_.pageSize());
    auto instruction = svcInstruction(kReturn);
    std::memcpy(pointer(trampoline_), &instruction, sizeof(instruction));
    memory_.protect(trampoline_, memory_.pageSize(), platform::Access::ReadExecute);

    Dynarmic::A64::UserConfig config;
    config.callbacks = this;
    config.processor_id = nextProcessor();
    config.global_monitor = &monitor();
    config.tpidr_el0 = &threadPointer_;
    config.tpidrro_el0 = &threadPointerReadOnly_;
    config.fastmem_pointer = 0;              // guest addresses are host addresses
    config.fastmem_address_space_bits = 48;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    config.silently_mirror_fastmem = true;
    config.fastmem_exclusive_access = true;
    config.enable_cycle_counting = false;
    config.wall_clock_cntpct = true;
    config.dczid_el0 = kDczid;
    config.ctr_el0 = kCtr;
    config.code_cache_size = kCodeCache;
    jit_ = std::make_unique<Dynarmic::A64::Jit>(config);
  }

  ~DynarmicCpu() override { memory_.release(trampoline_, memory_.pageSize()); }
  DynarmicCpu(const DynarmicCpu&) = delete;
  DynarmicCpu& operator=(const DynarmicCpu&) = delete;

  std::optional<std::uint64_t> call(std::uintptr_t function,
                                    std::span<const std::uint64_t> arguments,
                                    std::uintptr_t stackTop) override {
    return call(function, arguments, {}, stackTop);
  }

  std::optional<std::uint64_t> call(std::uintptr_t function,
                                    std::span<const std::uint64_t> arguments,
                                    std::span<const std::uint64_t> vectors,
                                    std::uintptr_t stackTop) override {
    if (vectors.size() > kMaxArguments) {
      error_ = "more than 8 float arguments";
      return std::nullopt;
    }
    for (std::size_t i = 0; i < vectors.size(); ++i) {
      jit_->SetVector(i, {vectors[i], 0});
    }
    error_.clear();
    auto inRegisters = std::min<std::size_t>(arguments.size(), kMaxArguments);
    for (std::size_t i = 0; i < inRegisters; ++i) {
      jit_->SetRegister(i, arguments[i]);
    }
    // the arguments after the eighth go on the stack, one 8-byte slot each (AAPCS64)
    auto onStack = arguments.size() - inRegisters;
    auto sp = (stackTop - onStack * sizeof(std::uint64_t)) & ~std::uintptr_t{15};
    for (std::size_t i = 0; i < onStack; ++i) {
      std::memcpy(reinterpret_cast<void*>(sp + i * sizeof(std::uint64_t)),  // NOLINT(performance-no-int-to-ptr)
                  &arguments[inRegisters + i], sizeof(std::uint64_t));
    }
    jit_->SetRegister(kLinkRegister, trampoline_);
    jit_->SetSP(sp);
    jit_->SetPC(function);
    returned_ = false;
    while (!returned_ && error_.empty()) {
      jit_->Run();
    }
    if (!error_.empty()) {
      return std::nullopt;
    }
    return jit_->GetRegister(0);
  }

  const std::string& error() const override { return error_; }
  void setThreadPointer(std::uint64_t value) override { threadPointer_ = value; }

 private:
  static std::uint8_t* pointer(std::uintptr_t address) {
    return reinterpret_cast<std::uint8_t*>(address);  // NOLINT(performance-no-int-to-ptr)
  }
  static std::uint32_t nextProcessor() {
    static std::atomic<std::uint32_t> next{0};
    return next++ % 1024;  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  }

  template <typename T>
  T read(std::uint64_t address) {
    T value{};
    if (address < kLowestAddress) {
      halt("read of address " + std::to_string(address));
      return value;
    }
    std::memcpy(&value, pointer(address), sizeof(T));
    return value;
  }
  template <typename T>
  void write(std::uint64_t address, T value) {
    if (address < kLowestAddress) {
      halt("write to address " + std::to_string(address));
      return;
    }
    std::memcpy(pointer(address), &value, sizeof(T));
  }
  template <typename T>
  bool exchange(std::uint64_t address, T value, T expected) {
    if (address < kLowestAddress) {
      halt("exclusive write to address " + std::to_string(address));
      return false;
    }
    return __atomic_compare_exchange_n(reinterpret_cast<T*>(address),  // NOLINT
                                       &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
  }
  void halt(const std::string& why) {
    error_ = why + " (pc " + std::to_string(jit_->GetPC()) + ")";
    jit_->HaltExecution();
  }

  // ---- dynarmic callbacks
  std::optional<std::uint32_t> MemoryReadCode(std::uint64_t address) override {
    if (address < kLowestAddress || !memory_.owns(address, sizeof(std::uint32_t))) {
      halt("jump to address " + std::to_string(address) + " from " +
           std::to_string(jit_->GetRegister(kLinkRegister)));
      return svcInstruction(kReturn);
    }
    return read<std::uint32_t>(address);
  }
  std::uint8_t MemoryRead8(std::uint64_t a) override { return read<std::uint8_t>(a); }
  std::uint16_t MemoryRead16(std::uint64_t a) override { return read<std::uint16_t>(a); }
  std::uint32_t MemoryRead32(std::uint64_t a) override { return read<std::uint32_t>(a); }
  std::uint64_t MemoryRead64(std::uint64_t a) override { return read<std::uint64_t>(a); }
  Dynarmic::A64::Vector MemoryRead128(std::uint64_t a) override {
    return {read<std::uint64_t>(a), read<std::uint64_t>(a + 8)};
  }
  void MemoryWrite8(std::uint64_t a, std::uint8_t v) override { write(a, v); }
  void MemoryWrite16(std::uint64_t a, std::uint16_t v) override { write(a, v); }
  void MemoryWrite32(std::uint64_t a, std::uint32_t v) override { write(a, v); }
  void MemoryWrite64(std::uint64_t a, std::uint64_t v) override { write(a, v); }
  void MemoryWrite128(std::uint64_t a, Dynarmic::A64::Vector v) override {
    write(a, v[0]);
    write(a + 8, v[1]);
  }
  bool MemoryWriteExclusive8(std::uint64_t a, std::uint8_t v, std::uint8_t e) override {
    return exchange(a, v, e);
  }
  bool MemoryWriteExclusive16(std::uint64_t a, std::uint16_t v, std::uint16_t e) override {
    return exchange(a, v, e);
  }
  bool MemoryWriteExclusive32(std::uint64_t a, std::uint32_t v, std::uint32_t e) override {
    return exchange(a, v, e);
  }
  bool MemoryWriteExclusive64(std::uint64_t a, std::uint64_t v, std::uint64_t e) override {
    return exchange(a, v, e);
  }
  bool MemoryWriteExclusive128(std::uint64_t a, Dynarmic::A64::Vector v,
                               Dynarmic::A64::Vector e) override {
    Uint128 value = (static_cast<Uint128>(v[1]) << 64U) | v[0];     // NOLINT
    Uint128 expected = (static_cast<Uint128>(e[1]) << 64U) | e[0];  // NOLINT
    return exchange(a, value, expected);
  }
  // The system-register reads dynarmic leaves to its host: the timer, its frequency, the CPU's id.
  void InterpreterFallback(std::uint64_t pc, std::size_t count) override {
    auto instruction = read<std::uint32_t>(pc);
    auto target = static_cast<int>(instruction & kRegisterMask);
    std::optional<std::uint64_t> value;
    switch (instruction & ~kRegisterMask) {
      case kReadVirtualCounter:
      case kReadPhysicalCounter:
        value = GetCNTPCT();
        break;
      case kReadCounterFrequency:
        value = kCounterHz;
        break;
      case kReadMainId:
        value = kMainId;
        break;
      default:
        break;
    }
    if (count != 1 || !value.has_value()) {
      std::array<char, 16> hex{};
      (void)std::snprintf(hex.data(), hex.size(), "%08x", instruction);
      halt("instruction " + std::string(hex.data()) + " that dynarmic cannot run at " +
           std::to_string(pc));
      return;
    }
    if (target != kZeroRegister) {
      jit_->SetRegister(static_cast<std::size_t>(target), *value);
    }
    jit_->SetPC(pc + 4);
  }
  void CallSVC(std::uint32_t number) override {
    if (number == kReturn) {
      returned_ = true;
      jit_->HaltExecution();
      return;
    }
    handler_.svc(number, *this);
  }
  void ExceptionRaised(std::uint64_t pc, Dynarmic::A64::Exception exception) override {
    using E = Dynarmic::A64::Exception;
    if (exception == E::Yield || exception == E::WaitForEvent || exception == E::WaitForInterrupt) {
      std::this_thread::yield();
      return;
    }
    if (exception == E::SendEvent || exception == E::SendEventLocal) {
      return;
    }
    halt("CPU exception " + std::to_string(static_cast<int>(exception)) + " at " +
         std::to_string(pc));
  }
  void AddTicks(std::uint64_t) override {}
  std::uint64_t GetTicksRemaining() override { return kTicks; }
  std::uint64_t GetCNTPCT() override {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(since).count();
    return static_cast<std::uint64_t>(ns) / 1000U * kCounterHz / 1'000'000U;  // NOLINT
  }

  // ---- registers for the handler
  std::uint64_t x(int index) const override {
    return jit_->GetRegister(static_cast<std::size_t>(index));
  }
  void setX(int index, std::uint64_t value) override {
    jit_->SetRegister(static_cast<std::size_t>(index), value);
  }
  std::uint64_t pc() const override { return jit_->GetPC(); }
  std::uint64_t v(int index) const override {
    return jit_->GetVector(static_cast<std::size_t>(index))[0];
  }
  void setV(int index, std::uint64_t low) override {
    jit_->SetVector(static_cast<std::size_t>(index), {low, 0});
  }
  std::uint64_t sp() const override { return jit_->GetSP(); }
  void setSp(std::uint64_t value) override { jit_->SetSP(value); }
  // from a host function: its thunk's "ret" goes to the end of the call, not back into the game
  void stop(const std::string& reason) override {
    jit_->SetRegister(kLinkRegister, trampoline_);
    halt(reason);
  }
  std::optional<std::uint64_t> callGuest(std::uintptr_t function,
                                         std::span<const std::uint64_t> arguments) override {
    // a second JIT: this one is inside its Run, which cannot be entered again
    if (!nested_) {
      nested_ = std::make_unique<DynarmicCpu>(handler_, memory_);
    }
    nested_->setThreadPointer(threadPointer_);
    auto result = nested_->call(function, arguments, jit_->GetSP() - kRedZone);
    if (!result.has_value()) {
      halt(nested_->error());
    }
    return result;
  }

  SvcHandler& handler_;
  platform::Memory& memory_;
  std::unique_ptr<Dynarmic::A64::Jit> jit_;
  std::uintptr_t trampoline_ = 0;
  std::uint64_t threadPointer_ = 0;
  std::uint64_t threadPointerReadOnly_ = 0;
  bool returned_ = false;
  std::string error_;
  std::unique_ptr<DynarmicCpu> nested_;
};

}  // namespace

std::unique_ptr<Cpu> dynarmicCpu(SvcHandler& handler, platform::Memory& memory) {
  return std::make_unique<DynarmicCpu>(handler, memory);
}

}  // namespace rr3::engine
