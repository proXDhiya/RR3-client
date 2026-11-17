// Performance memo hooks: a game function whose answer changes with time only
// (never within a frame) is answered from a short cache. The menus ask "is this quest over?" for
// every quest on every frame. Each hook names a function of this exact game library, its first eight
// bytes (checked first: another version of the game gets no hook), how many arguments make its answer,
// and how long an answer is kept. Only the running copy in memory changes, never the files.
//
// Text measuring: the menus size their labels by measuring sample texts ("99", "XX mins", a long car
// name). A measurement the game's own text cache misses makes a text object (through the Java
// GlyphVector) only to read its size, then deletes it again: thousands of times a second on a career
// with a timer on screen. The "text_measure" hook keeps those objects per font and text instead.
//
// RR3_PERF_HOOKS=0 turns every hook off, RR3_PERF_HOOKS=name,name picks some.
#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/runtime/Runtime.h"
#include "platform/Memory.h"

namespace rr3::engine {

struct MemoHook {
  std::string name;
  std::uint64_t offset;       // in libRealRacing3.so
  std::uint64_t firstBytes;   // the first two instructions, little-endian
  int arguments;              // x0.. that make the answer
  int milliseconds;           // how long an answer is kept
};

// the hooks for Real Racing 3 14.0.1 (arm64)
std::vector<MemoHook> memoHooks();

// The text objects made for measuring, kept per (font, UTF-16 text), the least recently used
// pushed out past the capacity. Not locked: its user holds a lock.
class TextMeasures {
 public:
  static constexpr std::size_t kCapacity = 600;
  explicit TextMeasures(std::size_t capacity = kCapacity) : capacity_(capacity) {}

  // the object kept for this font and text, now the most recently used
  std::optional<std::uint64_t> find(std::uint64_t font, const std::u16string& text);
  bool contains(std::uint64_t font, const std::u16string& text) const;
  // keeps an object not held yet; the oldest object when one had to go
  std::optional<std::uint64_t> keep(std::uint64_t font, std::u16string text, std::uint64_t object);
  // every object, the cache emptied
  std::vector<std::uint64_t> takeAll();
  std::size_t size() const { return order_.size(); }

 private:
  using Key = std::pair<std::uint64_t, std::u16string>;
  std::size_t capacity_;
  std::list<std::pair<Key, std::uint64_t>> order_;  // the most recently used first
  std::map<Key, std::list<std::pair<Key, std::uint64_t>>::iterator> index_;
};

// The text sizes measured are for the old window size: the kept objects go before the next
// measurement.
void flushTextMeasures();

// install every hook whose bytes match (the memo hooks, then text_measure); the names installed
std::vector<std::string> installMemoHooks(Runtime& runtime, platform::Memory& memory, std::uintptr_t libraryBase,
                                          const std::vector<MemoHook>& hooks);

}  // namespace rr3::engine
