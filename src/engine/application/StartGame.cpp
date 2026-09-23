#include "engine/application/StartGame.h"

#include <array>
#include <cstring>
#include <vector>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine {

StartGame::StartGame(platform::Memory& memory, LibrarySource source, Runtime& runtime,
                     std::uint64_t javaVm)
    : memory_(memory), source_(std::move(source)), runtime_(runtime), javaVm_(javaVm) {
  stack_ = memory_.allocate(kStackSize);
  threadBlock_ = memory_.allocate(kThreadBlockSize);
  // Android's thread block: slot 0 points to itself
  // NOLINTNEXTLINE(performance-no-int-to-ptr): guest addresses are host addresses
  std::memcpy(reinterpret_cast<void*>(threadBlock_), &threadBlock_, sizeof(threadBlock_));
  libc::setMainThreadStack(stack_, kStackSize);
  cpu_ = dynarmicCpu(runtime_, memory_);
  cpu_->setThreadPointer(threadBlock_);
}

StartGame::~StartGame() {
  cpu_.reset();
  memory_.release(stack_, kStackSize);
  memory_.release(threadBlock_, kThreadBlockSize);
}

std::string StartGame::callNative(std::uintptr_t function, std::uint64_t env, std::uint64_t self,
                                  std::span<const std::uint64_t> arguments,
                                  std::span<const std::uint64_t> floats) {
  std::vector<std::uint64_t> all = {env, self};
  all.insert(all.end(), arguments.begin(), arguments.end());
  return cpu_->call(function, all, floats, stack_ + kStackSize).has_value() ? "" : cpu_->error();
}

StartReport StartGame::run(const std::string& library) {
  StartReport report;
  report.game = LoadGame(memory_, source_, [this](const std::string& name) {
                  return runtime_.resolve(name);
                }).run(library);
  for (const auto& name : report.game.order) {
    report.initializers += report.game.libraries.at(name).initializers.size();
  }
  std::vector<libc::GameLibrary> libraries;
  for (const auto& name : report.game.order) {
    const auto& library = report.game.libraries.at(name);
    libraries.push_back({name, library.base, library.size, library.exports});
  }
  libc::installDynamic(runtime_, std::move(libraries));
  // as Android loads a library: its initializers (argc, argv, envp), then JNI_OnLoad(vm, NULL)
  const std::array<std::uint64_t, 3> noArguments = {0, 0, 0};
  for (const auto& name : report.game.order) {
    const auto& library = report.game.libraries.at(name);
    for (auto initializer : library.initializers) {
      if (!cpu_->call(initializer, noArguments, stack_ + kStackSize).has_value()) {
        report.stoppedIn = name;
        report.reason = cpu_->error();
        return report;
      }
      ++report.initializersRun;
    }
    auto onLoad = library.exports.find("JNI_OnLoad");
    if (onLoad != library.exports.end()) {
      const std::array<std::uint64_t, 2> arguments = {javaVm_, 0};
      if (!cpu_->call(onLoad->second, arguments, stack_ + kStackSize).has_value()) {
        report.stoppedIn = name + " (JNI_OnLoad)";
        report.reason = cpu_->error();
        return report;
      }
      report.javaLoaded.push_back(name);
    }
  }
  return report;
}

}  // namespace rr3::engine
