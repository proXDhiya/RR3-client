#include "engine/runtime/Android.h"

#include <algorithm>
#include <charconv>
#include <cctype>

#include "engine/runtime/libc/Descriptors.h"
#include "engine/runtime/libc/Network.h"
#include "platform/Network.h"
#include "platform/Platform.h"

namespace rr3::engine {

std::unique_ptr<Runtime> androidRuntime(platform::Memory& memory, platform::Files& files,
                                        const AndroidPaths& paths, const libc::LogSink& log,
                                        const std::string& multiplayerHost) {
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
  // sound: the volume and mute settings (100 and off unless set)
  {
    auto volume = platform::current()->aid("RR3_VOLUME");
    int level = 100;
    if (!volume.empty()) std::from_chars(volume.data(), volume.data() + volume.size(), level);
    libc::installOpenSl(*runtime, memory, level, platform::current()->aid("RR3_MUTE") == "1");
  }
  // one network for the process, as the PC has
  static auto network = platform::network();
  descriptors.network(network.get());
  auto host = network->hostName();
  std::transform(host.begin(), host.end(), host.begin(), [](unsigned char ch) { return std::tolower(ch); });
  // the multiplayer host: the chosen server's, else the test aid, else this PC
  auto multiplayer = multiplayerHost.empty() ? platform::current()->aid("RR3_MP_SERVER") : multiplayerHost;
  libc::installNetwork(*runtime, descriptors, memory, {host, multiplayer.empty() ? "127.0.0.1" : multiplayer});
  return runtime;
}

}  // namespace rr3::engine
