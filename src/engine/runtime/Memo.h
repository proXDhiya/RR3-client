// Performance memo hooks, as the reference's: a game function whose answer changes with time only
// (never within a frame) is answered from a short cache. The menus ask "is this quest over?" for
// every quest on every frame. Each hook names a function of this exact game library, its first eight
// bytes (checked first: another version of the game gets no hook), how many arguments make its answer,
// and how long an answer is kept. Only the running copy in memory changes, never the files.
#pragma once

#include <cstdint>
#include <string>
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

// install every hook whose bytes match; the names installed
std::vector<std::string> installMemoHooks(Runtime& runtime, platform::Memory& memory, std::uintptr_t libraryBase,
                                          const std::vector<MemoHook>& hooks);

}  // namespace rr3::engine
