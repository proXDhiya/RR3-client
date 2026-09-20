#include "engine/application/LoadGame.h"

#include <algorithm>

namespace rr3::engine {

LoadedGame LoadGame::run(const std::string& library) const {
  LoadedGame game;
  std::vector<std::string> visiting;
  load(library, game, visiting);
  return game;
}

void LoadGame::load(const std::string& name, LoadedGame& game,
                    std::vector<std::string>& visiting) const {
  if (game.libraries.count(name) != 0 ||
      std::find(visiting.begin(), visiting.end(), name) != visiting.end()) {
    return;
  }
  auto bytes = source_(name);
  if (!bytes.has_value()) {
    return;  // a system library (libc.so, libGLESv2.so): the runtime provides it
  }
  visiting.push_back(name);
  for (const auto& dependency : neededLibraries(*bytes)) {
    load(dependency, game, visiting);  // first, so its exports resolve this library's imports
  }
  auto resolve = [&game, this](const std::string& symbol) -> std::uintptr_t {
    for (const auto& loaded : game.order) {
      const auto& exports = game.libraries.at(loaded).exports;
      auto found = exports.find(symbol);
      if (found != exports.end()) {
        return found->second;
      }
    }
    return runtime_(symbol);
  };
  LoadError error;
  auto loaded = loader_.load(*bytes, resolve, error);
  visiting.pop_back();
  if (!loaded.has_value()) {
    game.errors.push_back(name + ": " + error.reason);
    return;
  }
  game.libraries.emplace(name, std::move(*loaded));
  game.order.push_back(name);
}

}  // namespace rr3::engine
