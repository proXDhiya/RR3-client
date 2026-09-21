#include "engine/runtime/Android.h"

namespace rr3::engine {

std::unique_ptr<Runtime> androidRuntime(platform::Memory& memory, const libc::LogSink& log) {
  auto runtime = std::make_unique<Runtime>(memory);
  libc::installStrings(*runtime);
  libc::installMemory(*runtime);
  libc::installMath(*runtime);
  libc::installStartup(*runtime, log);
  libc::installFormat(*runtime);
  libc::installThreads(*runtime, memory);
  libc::installSyscalls(*runtime);
  libc::installLocale(*runtime);
  return runtime;
}

}  // namespace rr3::engine
