#include "engine/runtime/Memo.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>

#include "platform/Platform.h"

namespace rr3::engine {
namespace {

constexpr std::uint32_t kRet = 0xD65F03C0;      // ret
constexpr std::uint32_t kLoadX16 = 0x58000050;  // ldr x16, #8
constexpr std::uint32_t kBranchX16 = 0xD61F0200; // br x16

// text_measure: makes a text object (font x1, text x2, layout x3) only to read its size and release
// it. Its callers only call getters on it, then the release, which keeps objects marked kept.
constexpr std::uint64_t kTextMeasure = 0x12c9a8c;
constexpr std::uint64_t kTextMeasureHead = 0x910003fda9bf7bfdULL;
constexpr std::uint64_t kKeptByte = 0x21;      // 0: "delete me on release" (the release at +0x12c9ad0)
constexpr std::uint64_t kLengthSlot = 0x28;    // the text object's methods: its length in UTF-16 units
constexpr std::uint64_t kCopySlot = 0x40;      // and a copy of its characters
constexpr std::uint64_t kDeleteSlot = 0x8;     // the text object's deleting destructor
constexpr std::uint32_t kLongestText = 1000;

std::atomic<std::uint64_t> flushes{0};  // flushTextMeasures() calls, seen by the hook at its next call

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

template <typename T>
T load(std::uint64_t address) {
  T value{};
  std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(T));  // NOLINT(performance-no-int-to-ptr)
  return value;
}

// The hooks RR3_PERF_HOOKS asks for: empty or "1" all, "0" none, else the names listed.
bool wanted(const std::string& name) {
  static const std::string choice = platform::current()->aid("RR3_PERF_HOOKS");
  if (choice.empty() || choice == "1") return true;
  std::set<std::string> names;
  std::stringstream list(choice);
  for (std::string item; std::getline(list, item, ',');) names.insert(item);
  return names.contains(name);
}

// The function's first eight bytes are these and can move to a trampoline: its trampoline (the two
// moved instructions, then a jump back to the rest of the function), or 0 with a log line.
std::uintptr_t trampolineFor(platform::Memory& memory, std::uintptr_t function, std::uint64_t firstBytes,
                             const std::string& name) {
  auto head = load<std::uint64_t>(function);
  auto first = static_cast<std::uint32_t>(head);
  auto second = static_cast<std::uint32_t>(head >> 32U);
  if (head != firstBytes || !movable(first) || !movable(second)) {
    std::cout << "performance hook " << name << ": the game's code is not what it expects: skipped\n";
    return 0;
  }
  auto trampoline = memory.allocate(memory.pageSize());
  if (trampoline == 0) return 0;
  std::array<std::uint32_t, 6> code{first, second, kLoadX16, kBranchX16, 0, 0};
  auto back = static_cast<std::uint64_t>(function + 8);
  std::memcpy(&code[4], &back, sizeof(back));
  std::memcpy(reinterpret_cast<void*>(trampoline), code.data(), sizeof(code));  // NOLINT(performance-no-int-to-ptr)
  memory.protect(trampoline, memory.pageSize(), platform::Access::ReadExecute);
  return trampoline;
}

// the function now enters the host function of this name: svc #thunk ; ret
void redirect(Runtime& runtime, platform::Memory& memory, std::uintptr_t function, const std::string& name) {
  auto svc = load<std::uint32_t>(runtime.resolve(name));
  auto page = function & ~(memory.pageSize() - 1);
  memory.protect(page, memory.pageSize() * 2, platform::Access::ReadWriteExecute);
  std::array<std::uint32_t, 2> code{svc, kRet};
  std::memcpy(reinterpret_cast<void*>(function), code.data(), sizeof(code));  // NOLINT(performance-no-int-to-ptr)
}

struct TextState {
  std::mutex lock;
  TextMeasures kept;
  std::uint64_t flushesSeen = flushes.load();
};

// The text object's characters through its own methods; empty when too long or the guest stopped.
std::optional<std::u16string> characters(Registers& registers, std::uint64_t text, bool& stopped) {
  auto table = load<std::uint64_t>(text);
  auto length = registers.callGuest(load<std::uint64_t>(table + kLengthSlot), std::array{text});
  if (!length) {
    stopped = true;
    return std::nullopt;
  }
  auto count = static_cast<std::uint32_t>(*length);
  if (count > kLongestText) return std::nullopt;
  thread_local std::array<char16_t, kLongestText> buffer{};
  auto at = reinterpret_cast<std::uint64_t>(buffer.data());
  if (!registers.callGuest(load<std::uint64_t>(table + kCopySlot), std::array<std::uint64_t, 3>{text, at, count})) {
    stopped = true;
    return std::nullopt;
  }
  return std::u16string(buffer.data(), count);
}

void markKept(std::uint64_t object, bool kept) {
  auto value = static_cast<std::uint8_t>(kept ? 1 : 0);
  std::memcpy(reinterpret_cast<void*>(object + kKeptByte), &value, 1);  // NOLINT(performance-no-int-to-ptr)
}

void release(Registers& registers, std::uint64_t object) {
  markKept(object, false);
  registers.callGuest(load<std::uint64_t>(load<std::uint64_t>(object) + kDeleteSlot), std::array{object});
}

bool installTextMeasure(Runtime& runtime, platform::Memory& memory, std::uintptr_t libraryBase) {
  auto function = libraryBase + kTextMeasure;
  auto trampoline = trampolineFor(memory, function, kTextMeasureHead, "text_measure");
  if (trampoline == 0) return false;
  auto state = std::make_shared<TextState>();
  std::string name = "rr3.perf.text_measure";
  runtime.function(name, [state, trampoline](Call& c) {
    std::array<std::uint64_t, 4> arguments{c.u64(0), c.u64(1), c.u64(2), c.u64(3)};
    auto font = arguments[1];
    auto text = arguments[2];
    auto layout = arguments[3];
    auto& registers = c.registers();
    if (auto now = flushes.load(); now != state->flushesSeen) {
      std::vector<std::uint64_t> old;
      {
        std::lock_guard guard(state->lock);
        state->flushesSeen = now;
        old = state->kept.takeAll();
      }
      for (auto object : old) release(registers, object);
    }
    std::optional<std::u16string> key;
    if (font != 0 && text != 0 && layout == 0) {
      bool stopped = false;
      key = characters(registers, text, stopped);
      if (stopped) return;  // the guest stopped: its reason stands
      if (key) {
        std::lock_guard guard(state->lock);
        if (auto found = state->kept.find(font, *key)) {
          c.returns(*found);
          return;
        }
      }
    }
    auto made = registers.callGuest(trampoline, arguments);
    if (!made) return;
    if (*made != 0 && key) {
      std::optional<std::uint64_t> old;
      {
        std::lock_guard guard(state->lock);
        if (!state->kept.contains(font, *key)) {
          markKept(*made, true);
          old = state->kept.keep(font, std::move(*key), *made);
        }
      }
      if (old) release(registers, *old);
    }
    c.returns(*made);
  });
  redirect(runtime, memory, function, name);
  return true;
}

}  // namespace

std::optional<std::uint64_t> TextMeasures::find(std::uint64_t font, const std::u16string& text) {
  auto found = index_.find(Key{font, text});
  if (found == index_.end()) return std::nullopt;
  order_.splice(order_.begin(), order_, found->second);
  return found->second->second;
}

bool TextMeasures::contains(std::uint64_t font, const std::u16string& text) const {
  return index_.contains(Key{font, text});
}

std::optional<std::uint64_t> TextMeasures::keep(std::uint64_t font, std::u16string text, std::uint64_t object) {
  Key key{font, std::move(text)};
  order_.emplace_front(key, object);
  index_[std::move(key)] = order_.begin();
  if (order_.size() <= capacity_) return std::nullopt;
  auto oldest = order_.back();
  index_.erase(oldest.first);
  order_.pop_back();
  return oldest.second;
}

std::vector<std::uint64_t> TextMeasures::takeAll() {
  std::vector<std::uint64_t> objects;
  objects.reserve(order_.size());
  for (const auto& item : order_) objects.push_back(item.second);
  order_.clear();
  index_.clear();
  return objects;
}

void flushTextMeasures() { flushes.fetch_add(1); }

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
    if (!wanted(hook.name) || hook.arguments > 4) continue;
    auto function = libraryBase + hook.offset;
    auto trampoline = trampolineFor(memory, function, hook.firstBytes, hook.name);
    if (trampoline == 0) continue;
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
    redirect(runtime, memory, function, name);
    installed.push_back(hook.name);
  }
  if (wanted("text_measure") && installTextMeasure(runtime, memory, libraryBase)) {
    installed.emplace_back("text_measure");
  }
  return installed;
}

}  // namespace rr3::engine
