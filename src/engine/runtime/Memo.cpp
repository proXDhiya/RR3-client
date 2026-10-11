#include "engine/runtime/Memo.h"

#include <array>
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>

namespace rr3::engine {
namespace {

constexpr std::uint32_t kRet = 0xD65F03C0;      // ret
constexpr std::uint32_t kLoadX16 = 0x58000050;  // ldr x16, #8
constexpr std::uint32_t kBranchX16 = 0xD61F0200; // br x16

// instructions that depend on where they are, so cannot move to the trampoline
bool movable(std::uint32_t insn) {
  constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 6> kPcRelative{{{0x1F000000, 0x10000000},
                                                                                {0x7C000000, 0x14000000},
                                                                                {0xFF000010, 0x54000000},
                                                                                {0x7E000000, 0x34000000},
                                                                                {0x7E000000, 0x36000000},
                                                                                {0x3B000000, 0x18000000}}};
  for (auto [mask, value] : kPcRelative) {
    if ((insn & mask) == value) return false;
  }
  return true;
}

struct Cache {
  std::mutex lock;
  std::map<std::array<std::uint64_t, 4>, std::pair<std::chrono::steady_clock::time_point, std::uint64_t>> answers;
};

}  // namespace

std::vector<MemoHook> memoHooks() {
  return {
      // true/false for one quest (x0): over or not; changes with time only, writes nothing
      {"quest_over", 0x9ac8e8, 0xa9017bfdd101c3ffULL, 1, 250},
  };
}

std::vector<std::string> installMemoHooks(Runtime& runtime, platform::Memory& memory, std::uintptr_t libraryBase,
                                          const std::vector<MemoHook>& hooks) {
  std::vector<std::string> installed;
  for (const auto& hook : hooks) {
    auto function = libraryBase + hook.offset;
    std::uint64_t head = 0;
    std::memcpy(&head, reinterpret_cast<const void*>(function), sizeof(head));  // NOLINT(performance-no-int-to-ptr)
    auto first = static_cast<std::uint32_t>(head);
    auto second = static_cast<std::uint32_t>(head >> 32U);
    if (head != hook.firstBytes || !movable(first) || !movable(second) || hook.arguments > 4) continue;
    // the trampoline: the two moved instructions, then a jump back to the rest of the function
    auto trampoline = memory.allocate(memory.pageSize());
    if (trampoline == 0) continue;
    std::array<std::uint32_t, 6> code{first, second, kLoadX16, kBranchX16, 0, 0};
    auto back = static_cast<std::uint64_t>(function + 8);
    std::memcpy(&code[4], &back, sizeof(back));
    std::memcpy(reinterpret_cast<void*>(trampoline), code.data(), sizeof(code));  // NOLINT(performance-no-int-to-ptr)
    memory.protect(trampoline, memory.pageSize(), platform::Access::ReadExecute);
    auto cache = std::make_shared<Cache>();
    auto keep = std::chrono::milliseconds(hook.milliseconds);
    auto count = hook.arguments;
    std::string name = "rr3.memo." + hook.name;
    runtime.function(name, [cache, keep, count, trampoline](Call& c) {
      std::array<std::uint64_t, 4> key{};
      std::vector<std::uint64_t> arguments;
      for (int i = 0; i < count; ++i) {
        key.at(static_cast<std::size_t>(i)) = c.u64(i);
        arguments.push_back(c.u64(i));
      }
      auto now = std::chrono::steady_clock::now();
      {
        std::lock_guard guard(cache->lock);
        auto found = cache->answers.find(key);
        if (found != cache->answers.end() && now - found->second.first < keep) {
          c.returns(found->second.second);
          return;
        }
      }
      auto answer = c.registers().callGuest(trampoline, arguments);
      if (!answer) return;  // the guest stopped: its reason stands
      std::lock_guard guard(cache->lock);
      cache->answers[key] = std::make_pair(now, *answer);
      c.returns(*answer);
    });
    // the function now enters the host: svc #thunk ; ret
    std::uint32_t svc = 0;
    std::memcpy(&svc, reinterpret_cast<const void*>(runtime.resolve(name)), sizeof(svc));  // NOLINT(performance-no-int-to-ptr)
    auto page = function & ~(memory.pageSize() - 1);
    memory.protect(page, memory.pageSize() * 2, platform::Access::ReadWriteExecute);
    std::array<std::uint32_t, 2> redirect{svc, kRet};
    std::memcpy(reinterpret_cast<void*>(function), redirect.data(), sizeof(redirect));  // NOLINT(performance-no-int-to-ptr)
    installed.push_back(hook.name);
  }
  return installed;
}

}  // namespace rr3::engine
