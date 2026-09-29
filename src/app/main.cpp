// rr3-client: the client of the Real Racing 3 restoration.
//   rr3-client check-game [folder]           checks the game folder (default: game)
//   rr3-client load-game [folder]            loads the game's libraries and lists the imports the
//                                            engine does not provide yet
//   rr3-client start-game [--trace] [folder] loads and starts the game without a window
//   rr3-client play [--trace] [folder]       plays the game in a window
// Exit code 0: done. 1: the game data is incomplete or the game stopped. 2: wrong use.
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

#include "app/Session.h"
#include "engine/application/LoadGame.h"
#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "platform/Memory.h"
#include "platform/Window.h"

namespace {

constexpr std::string_view kUsage =
    "usage: rr3-client check-game|load-game|start-game|play [--trace] [folder]\n";

int checkGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  std::cout << rr3::gamefiles::CheckGame::describe(report);
  return report.complete() ? 0 : 1;
}

int loadGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  if (!report.complete()) {
    std::cout << rr3::gamefiles::CheckGame::describe(report);
    return 1;
  }
  auto memory = rr3::platform::memory();
  auto source = [&game](const std::string& name) { return game.apkEntry("lib/arm64-v8a/" + name); };
  auto none = [](const std::string&) { return std::uintptr_t{0}; };
  auto loaded = rr3::engine::LoadGame(*memory, source, none).run("libRealRacing3.so");
  for (const auto& name : loaded.order) {
    const auto& library = loaded.libraries.at(name);
    std::cout << name << ": " << library.exports.size() << " exports, "
              << library.initializers.size() << " initializers, " << library.unresolved.size()
              << " imports not provided\n";
    for (const auto& symbol : library.unresolved) {
      std::cout << "  " << symbol << "\n";
    }
  }
  for (const auto& error : loaded.errors) {
    std::cout << "error: " << error << "\n";
  }
  return loaded.errors.empty() ? 0 : 1;
}

// The game's own threads still run when it stops: end the process at once, as Android ends a
// stopped app, rather than tear the runtime down under them.
[[noreturn]] void end(bool ok) {
  std::cout.flush();
  std::cerr.flush();
  std::_Exit(ok ? 0 : 1);
}

void startGame(const std::filesystem::path& folder, bool trace) {
  rr3::app::Session session(folder, trace);
  std::string why;
  if (!session.ready(why)) {
    std::cout << why;
    end(false);
  }
  end(session.start());
}

#ifdef RR3_WINDOW
// screen orientation and rotation the game is told: landscape, turned 90 degrees
constexpr std::uint64_t kLandscape = 2;
constexpr std::uint64_t kRotation90 = 1;
constexpr std::int32_t kWidth = 1280;
constexpr std::int32_t kHeight = 720;

void play(const std::filesystem::path& folder, bool trace) {
  rr3::app::Session session(folder, trace);
  std::string why;
  if (!session.ready(why)) {
    std::cout << why;
    end(false);
  }
  auto window = rr3::platform::openWindow("Real Racing 3", kWidth, kHeight, why);
  if (!window) {
    std::cout << "no window: " << why << "\n";
    end(false);
  }
  session.graphics([&window](const std::string& name) { return window->glFunction(name); });
  session.screen(window->width(), window->height());
  session.asker([&window](const std::string& title, const std::string& text,
                          const std::vector<std::string>& buttons) {
    return window->ask(title, text, buttons);
  });
  if (!session.start()) {
    end(false);
  }
  auto step = [&session](const std::string& name, std::vector<std::uint64_t> ints = {},
                         std::vector<float> floats = {}) {
    auto stopped = session.activity(name, std::move(ints), std::move(floats));
    if (!stopped.empty()) {
      std::cout << "MainActivity." << name << " stopped: " << stopped << "\n";
      end(false);
    }
  };
  step("onViewCreatedJNI");
  step("onViewChangedJNI", {static_cast<std::uint64_t>(window->width()),
                            static_cast<std::uint64_t>(window->height()), kLandscape, kRotation90});
  step("onWindowFocusChangedJNI", {1});
  std::cout << "playing\n";
  for (;;) {
    for (const auto& event : window->events()) {
      using Kind = rr3::platform::WindowEvent::Kind;
      switch (event.kind) {
        case Kind::Quit:
          step("onPauseJNI");
          end(true);
        case Kind::Press:
          step("onTouchBeginJNI", {0}, {event.x, event.y});
          break;
        case Kind::Move:
          step("onTouchMoveJNI", {0}, {event.x, event.y});
          break;
        case Kind::Release:
          step("onTouchEndJNI", {0, 1}, {event.x, event.y});
          break;
        case Kind::Resize:
          session.screen(event.width, event.height);
          step("onViewChangedJNI",
               {static_cast<std::uint64_t>(event.width), static_cast<std::uint64_t>(event.height),
                kLandscape, kRotation90});
          break;
        case Kind::Key:
          break;
      }
    }
    session.frameQueue();
    step("onViewRenderJNI", {kLandscape, kRotation90});
    window->swap();
  }
}
#endif

}  // namespace

int main(int argc, char** argv) {
  std::span<char*> all(argv, static_cast<std::size_t>(argc));
  std::vector<std::string_view> args(all.begin(), all.end());
  bool trace = std::erase(args, std::string_view("--trace")) > 0;
  if (args.size() < 2 || args.size() > 3) {
    std::cerr << kUsage;
    return 2;
  }
  auto command = args[1];
  auto folder = args.size() == 3 ? std::filesystem::path(args[2]) : std::filesystem::path("game");
  if (command == "check-game") {
    return checkGame(folder);
  }
  if (command == "load-game") {
    return loadGame(folder);
  }
  if (command == "start-game") {
    startGame(folder, trace);
  }
#ifdef RR3_WINDOW
  if (command == "play") {
    play(folder, trace);
  }
#else
  if (command == "play") {
    std::cerr << "this client was built without its game window (see the README)\n";
    return 2;
  }
#endif
  std::cerr << kUsage;
  return 2;
}
