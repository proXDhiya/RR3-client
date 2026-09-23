// Use case: start the game as Android does before its first frame: load its libraries, then run
// each library's initializers in the order the libraries were loaded.
#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>

#include "engine/application/LoadGame.h"
#include "engine/cpu/Cpu.h"
#include "engine/runtime/Runtime.h"

namespace rr3::engine {

struct StartReport {
  LoadedGame game;
  std::size_t initializersRun = 0;
  std::size_t initializers = 0;
  std::vector<std::string> javaLoaded;  // the libraries whose JNI_OnLoad ran
  std::string stoppedIn;                // the library whose initializer stopped, empty when all ran
  std::string reason;                   // why it stopped
};

class StartGame {
 public:
  // javaVm: the JavaVM* each library's JNI_OnLoad gets
  StartGame(platform::Memory& memory, LibrarySource source, Runtime& runtime, std::uint64_t javaVm);
  ~StartGame();
  StartGame(const StartGame&) = delete;
  StartGame& operator=(const StartGame&) = delete;

  StartReport run(const std::string& library);

  // Calls a native method of the game on the main thread: (JNIEnv*, this or class, arguments).
  // Empty when it returned, else why it stopped.
  std::string callNative(std::uintptr_t function, std::uint64_t env, std::uint64_t self,
                         std::span<const std::uint64_t> arguments,
                         std::span<const std::uint64_t> floats = {});

  // The main guest thread's stack and thread block.
  static constexpr std::size_t kStackSize = std::size_t{8} * 1024 * 1024;
  static constexpr std::size_t kThreadBlockSize = 4096;

 private:
  platform::Memory& memory_;
  LibrarySource source_;
  Runtime& runtime_;
  std::uint64_t javaVm_;
  std::uintptr_t stack_ = 0;
  std::uintptr_t threadBlock_ = 0;
  std::unique_ptr<Cpu> cpu_;
};

}  // namespace rr3::engine
