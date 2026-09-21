#include "engine/application/StartGame.h"

#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine {

StartGame::StartGame(platform::Memory& memory, LibrarySource source, Runtime& runtime)
    : memory_(memory), source_(std::move(source)), runtime_(runtime) {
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

StartReport StartGame::run(const std::string& library) {
  StartReport report;
  report.game = LoadGame(memory_, source_, [this](const std::string& name) {
                  return runtime_.resolve(name);
                }).run(library);
  for (const auto& name : report.game.order) {
    report.initializers += report.game.libraries.at(name).initializers.size();
  }
  // the initializers' arguments: (argc, argv, envp), as Android's linker passes them
  const std::uint64_t noArguments[] = {0, 0, 0};  // NOLINT(modernize-avoid-c-arrays)
  for (const auto& name : report.game.order) {
    for (auto initializer : report.game.libraries.at(name).initializers) {
      if (!cpu_->call(initializer, noArguments, stack_ + kStackSize).has_value()) {
        report.stoppedIn = name;
        report.reason = cpu_->error();
        return report;
      }
      ++report.initializersRun;
    }
  }
  return report;
}

}  // namespace rr3::engine
