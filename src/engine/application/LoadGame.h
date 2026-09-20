// Use case: load the game's libraries from the player's APK, in the order they need each other,
// and say what each one imports that nothing provides yet.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "engine/loader/Elf.h"

namespace rr3::engine {

// The bytes of a library of the APK by its name (libRealRacing3.so), or nothing.
using LibrarySource = std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;

struct LoadedGame {
  std::map<std::string, LoadedLibrary> libraries;  // by file name
  std::vector<std::string> order;                  // the order they were loaded in
  std::vector<std::string> errors;                 // a library that could not be loaded, and why
};

class LoadGame {
 public:
  LoadGame(platform::Memory& memory, LibrarySource source, Resolver runtime)
      : loader_(memory), source_(std::move(source)), runtime_(std::move(runtime)) {}

  // Loads this library and, first, every library of the APK it needs. A symbol comes from a
  // library loaded before it, then from the runtime.
  LoadedGame run(const std::string& library) const;

 private:
  void load(const std::string& name, LoadedGame& game, std::vector<std::string>& visiting) const;

  ElfLoader loader_;
  LibrarySource source_;
  Resolver runtime_;
};

}  // namespace rr3::engine
