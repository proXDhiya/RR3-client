#include "engine/runtime/Android.h"

#include "engine/runtime/libc/Descriptors.h"

namespace rr3::engine {

std::unique_ptr<Runtime> androidRuntime(platform::Memory& memory, platform::Files& files,
                                        const AndroidPaths& paths, const libc::LogSink& log) {
  auto runtime = std::make_unique<Runtime>(memory);
  libc::installStrings(*runtime);
  libc::installMemory(*runtime);
  libc::installMath(*runtime);
  libc::installStartup(*runtime, log);
  libc::installFormat(*runtime);
  libc::installThreads(*runtime, memory);
  libc::installSyscalls(*runtime);
  libc::installLocale(*runtime);
  libc::installProcess(*runtime, memory);
  libc::installTime(*runtime);
  libc::installSignals(*runtime);
  libc::installJumps(*runtime);
  libc::installScan(*runtime);
  libc::installAddresses(*runtime);
  auto& descriptors = libc::installFiles(*runtime, files, memory, paths, log);
  libc::installStdio(*runtime, descriptors, memory);
  return runtime;
}

}  // namespace rr3::engine
