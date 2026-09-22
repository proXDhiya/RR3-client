// rr3-client: the client of the Real Racing 3 restoration.
//   rr3-client check-game [folder]   checks the game folder (default: game) and prints the report.
//   rr3-client load-game [folder]    loads the game's libraries from its APK and lists, for each,
//   the
//                                    imports the engine does not provide yet.
// Exit code 0: done. 1: the game data is incomplete or a library failed to load. 2: wrong use.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

#include "engine/application/LoadGame.h"
#include "engine/application/StartGame.h"
#include "engine/jni/Java.h"
#include "engine/jni/Jni.h"
#include "engine/jni/classes/Classes.h"
#include "engine/runtime/Android.h"
#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "platform/Files.h"
#include "platform/Memory.h"
#include "platform/Platform.h"

namespace {

int checkGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  std::cout << rr3::gamefiles::CheckGame::describe(report);
  return report.complete() ? 0 : 1;
}

constexpr std::string_view kGameLibrary = "libRealRacing3.so";
constexpr std::string_view kActivity = "com/firemint/realracing/MainActivity";
constexpr std::string_view kLibraryFolder = "lib/arm64-v8a/";

int loadGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  if (!report.complete()) {
    std::cout << rr3::gamefiles::CheckGame::describe(report);
    return 1;
  }
  auto memory = rr3::platform::memory();
  auto source = [&game](const std::string& name) {
    return game.apkEntry(std::string(kLibraryFolder) + name);
  };
  auto runtime = [](const std::string&) { return std::uintptr_t{0}; };
  auto loaded = rr3::engine::LoadGame(*memory, source, runtime).run(std::string(kGameLibrary));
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

// a random id for the game's "device", made once and kept in the profile
std::string deviceId(const std::filesystem::path& profile) {
  auto file = profile / "device-id";
  std::ifstream in(file);
  std::string id;
  if (in >> id && id.size() == 16) {
    return id;
  }
  std::random_device random;
  std::string hex = "0123456789abcdef";
  id.clear();
  for (int i = 0; i < 16; ++i) {
    id.push_back(hex[random() % hex.size()]);
  }
  std::ofstream(file) << id << "\n";
  return id;
}

int startGame(const std::filesystem::path& folder, bool trace) {
  rr3::gamefiles::FolderGame game(folder);
  auto check = rr3::gamefiles::CheckGame(game).run();
  if (!check.complete()) {
    std::cout << rr3::gamefiles::CheckGame::describe(check);
    return 1;
  }
  auto memory = rr3::platform::memory();
  auto files = rr3::platform::files();
  // a test profile: the real profiles come with task 5
  auto profile = rr3::platform::current()->folders().data / "profiles" / "test";
  std::filesystem::create_directories(profile);
  rr3::engine::AndroidPaths paths({folder / "files", profile});
  auto runtime = rr3::engine::androidRuntime(
      *memory, *files, paths, [](int priority, const std::string& tag, const std::string& text) {
        std::cout << "[game " << priority << " " << tag << "] " << text << "\n";
      });
  auto source = [&game](const std::string& name) {
    return game.apkEntry(std::string(kLibraryFolder) + name);
  };
  if (trace) {
    runtime->trace([](const std::string& name) {
      std::cerr << "call " << name << " thread " << std::this_thread::get_id() << '\n'
                << std::flush;
    });
  }
  rr3::engine::jni::Vm java(
      [](const std::string& text) { std::cout << "[java] " << text << "\n"; });
  rr3::engine::jni::installLanguage(java);
  rr3::engine::jni::installGame(java, {deviceId(profile), check.version->text()});
  rr3::engine::jni::Jni jni(*runtime, *memory, java);
  rr3::engine::StartGame start(*memory, source, *runtime, jni.javaVm());
  auto report = start.run(std::string(kGameLibrary));
  std::cout << "initializers run: " << report.initializersRun << " of " << report.initializers
            << "\n";
  for (const auto& name : report.javaLoaded) {
    std::cout << "JNI_OnLoad of " << name << " ran\n";
  }
  if (!report.stoppedIn.empty()) {
    std::cout << "stopped in " << report.stoppedIn << ": " << report.reason << "\n";
    for (const auto& name : report.game.order) {
      const auto& library = report.game.libraries.at(name);
      std::cout << "  " << name << " at " << library.base << ", " << library.size << " bytes\n";
    }
  }
  for (const auto& error : report.game.errors) {
    std::cout << "error: " << error << "\n";
  }
  bool started = report.stoppedIn.empty() && report.game.errors.empty();
  if (started) {
    // the game's activity, as Android starts it
    std::uint64_t activity = java.make({std::string(kActivity), {}, {}});
    jni.exports([&report](const std::string& symbol) -> std::uintptr_t {
      for (const auto& [name, library] : report.game.libraries) {
        auto found = library.exports.find(symbol);
        if (found != library.exports.end()) return found->second;
      }
      return 0;
    });
    struct Step {
      const char* name;
      std::vector<std::uint64_t> arguments;
    };
    for (const auto& step : {Step{"SetRunningOnAndroidTv", {0}}, Step{"onCreateJNI", {}},
                             Step{"onStartJNI", {}}, Step{"onResumeJNI", {}}}) {
      auto native = jni.native(std::string(kActivity), step.name);
      if (!native) {
        std::cout << "the game has no native method " << step.name << "\n";
        started = false;
        break;
      }
      auto stopped = start.callNative(*native, jni.env(), activity, step.arguments);
      if (!stopped.empty()) {
        std::cout << "MainActivity." << step.name << " stopped: " << stopped << "\n";
        started = false;
        break;
      }
      std::cout << "MainActivity." << step.name << " ran\n";
    }
  }
  // the game's own threads still run: end the process now, as Android ends a stopped app, rather
  // than tear down the runtime under them
  std::cout.flush();
  std::cerr.flush();
  std::_Exit(started ? 0 : 1);
}

}  // namespace

int main(int argc, char** argv) {
  std::span<char*> all(argv, static_cast<std::size_t>(argc));
  std::vector<std::string_view> args(all.begin(), all.end());
  bool trace = std::erase(args, std::string_view("--trace")) > 0;
  if (args.size() < 2 || args.size() > 3) {
    std::cerr << "usage: rr3-client check-game|load-game|start-game [--trace] [folder]\n";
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
    return startGame(folder, trace);
  }
  std::cerr << "usage: rr3-client check-game|load-game|start-game [--trace] [folder]\n";
  return 2;
}
