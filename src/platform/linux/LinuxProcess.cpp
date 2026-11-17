// The process and the PC through /proc.
#include <fcntl.h>
#include <sys/file.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "platform/Process.h"

namespace rr3::platform {
namespace {

double ticks() {
  static const double perSecond = static_cast<double>(sysconf(_SC_CLK_TCK));
  return perSecond > 0 ? perSecond : 100.0;
}

double pageMb() { return static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0); }

}  // namespace

ProcessStats processStats() {
  ProcessStats out;
  std::ifstream stat("/proc/self/stat");
  std::string text((std::istreambuf_iterator<char>(stat)), std::istreambuf_iterator<char>());
  auto close = text.rfind(')');
  if (close != std::string::npos) {
    std::istringstream fields(text.substr(close + 2));
    std::string field;
    // fields from 3 (state): utime is 14, stime 15, num_threads 20, vsize 23, rss 24
    for (int index = 3; fields >> field; ++index) {
      if (index == 14 || index == 15) out.cpuSeconds += std::strtod(field.c_str(), nullptr) / ticks();
      if (index == 20) out.threads = std::atoi(field.c_str());
      if (index == 23) out.vmsMb = std::strtod(field.c_str(), nullptr) / (1024.0 * 1024.0);
      if (index == 24) {
        out.rssMb = std::strtod(field.c_str(), nullptr) * pageMb();
        break;
      }
    }
  }
  return out;
}

SystemStats systemStats() {
  SystemStats out;
  std::ifstream stat("/proc/stat");
  std::string cpu;
  stat >> cpu;
  double values[10] = {};  // NOLINT(modernize-avoid-c-arrays)
  for (double& v : values) stat >> v;
  double idle = values[3] + values[4];
  for (double v : values) out.totalSeconds += v;
  out.busySeconds = (out.totalSeconds - idle) / ticks();
  out.totalSeconds /= ticks();
  std::ifstream meminfo("/proc/meminfo");
  std::string key;
  double kb = 0;
  std::string unit;
  while (meminfo >> key >> kb >> unit) {
    if (key == "MemTotal:") out.memTotalMb = kb / 1024.0;
    if (key == "MemAvailable:") out.memAvailableMb = kb / 1024.0;
  }
  out.cores = static_cast<int>(std::thread::hardware_concurrency());
  return out;
}

HostSummary hostSummary() {
  HostSummary out;
  std::ifstream cpuinfo("/proc/cpuinfo");
  for (std::string line; std::getline(cpuinfo, line);) {
    if (line.rfind("model name", 0) == 0) {
      out.cpu = line.substr(line.find(':') + 2);
      break;
    }
  }
  out.cores = static_cast<int>(std::thread::hardware_concurrency());
  out.ramMb = static_cast<int>(systemStats().memTotalMb);
  utsname name{};
  if (uname(&name) == 0) out.kernel = name.release;
  const char* session = std::getenv("XDG_SESSION_TYPE");
  out.display = session != nullptr ? session : "";
  return out;
}

int processId() { return static_cast<int>(getpid()); }

namespace {

class LinuxFileLock final : public FileLock {
 public:
  explicit LinuxFileLock(int fd) : fd_(fd) {}
  ~LinuxFileLock() override { ::close(fd_); }
  LinuxFileLock(const LinuxFileLock&) = delete;
  LinuxFileLock& operator=(const LinuxFileLock&) = delete;

 private:
  int fd_;
};

}  // namespace

std::unique_ptr<FileLock> lockFile(const std::filesystem::path& path) {
  int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);  // NOLINT(cppcoreguidelines-pro-type-vararg)
  if (fd < 0) return nullptr;
  if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    ::close(fd);
    return nullptr;
  }
  return std::make_unique<LinuxFileLock>(fd);
}

}  // namespace rr3::platform
