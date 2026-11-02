// What the PC tells of this process and of itself, for the session records.
#pragma once

#include <cstdint>
#include <string>

namespace rr3::platform {

struct ProcessStats {
  double cpuSeconds = 0;  // user + system time so far
  double rssMb = 0;
  double vmsMb = 0;
  int threads = 0;
};
ProcessStats processStats();

struct SystemStats {
  double busySeconds = 0;   // all CPUs, since boot
  double totalSeconds = 0;
  double memTotalMb = 0;
  double memAvailableMb = 0;
  int cores = 0;
};
SystemStats systemStats();

struct HostSummary {
  std::string cpu;
  int cores = 0;
  int ramMb = 0;
  std::string kernel;
  std::string display;
};
HostSummary hostSummary();

int processId();

}  // namespace rr3::platform
