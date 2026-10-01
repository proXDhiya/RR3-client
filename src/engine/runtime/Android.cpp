#include "engine/runtime/Android.h"

#include <algorithm>
#include <cctype>

#include "engine/runtime/libc/Descriptors.h"
#include "engine/runtime/libc/Network.h"
#include "platform/Network.h"
#include "platform/Platform.h"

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
  // one network for the process, as the PC has
  static auto network = platform::network();
  descriptors.network(network.get());
  auto host = network->hostName();
  std::transform(host.begin(), host.end(), host.begin(), [](unsigned char ch) { return std::tolower(ch); });
  auto multiplayer = platform::current()->aid("RR3_MP_SERVER");
  libc::installNetwork(*runtime, descriptors, memory, {host, multiplayer.empty() ? "127.0.0.1" : multiplayer});
  return runtime;
}

}  // namespace rr3::engine
