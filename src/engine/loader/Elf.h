// An ARM64 Android shared library (ELF64, little endian) and its loading into guest memory: the
// segments mapped, the relocations applied, the imports resolved, the exports listed.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "platform/Memory.h"

namespace rr3::engine {

// What a library needs from the others, by name: the address of the symbol, or 0 when no library
// has it.
using Resolver = std::function<std::uintptr_t(const std::string& name)>;

struct LoadedLibrary {
  std::uintptr_t base = 0;
  std::size_t size = 0;
  std::map<std::string, std::uintptr_t> exports;
  std::vector<std::uintptr_t> initializers;  // DT_INIT_ARRAY, in order
  std::vector<std::string> needed;           // DT_NEEDED
  std::vector<std::string> unresolved;       // imports no resolver knew
};

struct LoadError {
  std::string reason;
};

// The libraries this file names as needed (DT_NEEDED), read without loading it. Empty for a file
// that is not a library or is damaged.
std::vector<std::string> neededLibraries(const std::vector<std::uint8_t>& file);

// Loads the library's bytes into memory from the platform. Every field of the file is checked
// against its size: a damaged or foreign file is refused with the reason.
class ElfLoader {
 public:
  explicit ElfLoader(platform::Memory& memory) : memory_(memory) {}

  std::optional<LoadedLibrary> load(const std::vector<std::uint8_t>& file, const Resolver& resolve,
                                    LoadError& error) const;

 private:
  platform::Memory& memory_;
};

}  // namespace rr3::engine
