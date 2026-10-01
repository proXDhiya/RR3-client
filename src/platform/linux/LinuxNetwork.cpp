// The Linux network: the game's sockets are the PC's sockets.
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>

#include "platform/Network.h"

namespace rr3::platform {
namespace {

std::int64_t result(std::int64_t value) { return value < 0 ? -errno : value; }

int fd(std::int64_t handle) { return static_cast<int>(handle); }

class LinuxNetwork final : public Network {
 public:
  std::int64_t socket(int domain, int type, int protocol) override {
    return result(::socket(domain, type | SOCK_CLOEXEC, protocol));
  }
  std::int64_t connect(std::int64_t h, const void* a, std::uint32_t n) override {
    return result(::connect(fd(h), static_cast<const sockaddr*>(a), n));
  }
  std::int64_t bind(std::int64_t h, const void* a, std::uint32_t n) override {
    return result(::bind(fd(h), static_cast<const sockaddr*>(a), n));
  }
  std::int64_t listen(std::int64_t h, int backlog) override { return result(::listen(fd(h), backlog)); }
  std::int64_t accept(std::int64_t h, void* a, std::uint32_t* n) override {
    socklen_t length = n != nullptr ? *n : 0;
    auto r = result(::accept4(fd(h), static_cast<sockaddr*>(a), n != nullptr ? &length : nullptr, SOCK_CLOEXEC));
    if (n != nullptr) *n = length;
    return r;
  }
  std::int64_t send(std::int64_t h, const void* d, std::uint64_t b, int flags, const void* to,
                    std::uint32_t toLength) override {
    return result(::sendto(fd(h), d, b, flags | MSG_NOSIGNAL, static_cast<const sockaddr*>(to), toLength));
  }
  std::int64_t receive(std::int64_t h, void* d, std::uint64_t b, int flags, void* from,
                       std::uint32_t* fromLength) override {
    socklen_t length = fromLength != nullptr ? *fromLength : 0;
    auto r = result(::recvfrom(fd(h), d, b, flags, static_cast<sockaddr*>(from),
                               fromLength != nullptr ? &length : nullptr));
    if (fromLength != nullptr) *fromLength = length;
    return r;
  }
  std::int64_t setOption(std::int64_t h, int level, int name, const void* v, std::uint32_t n) override {
    return result(::setsockopt(fd(h), level, name, v, n));
  }
  std::int64_t option(std::int64_t h, int level, int name, void* v, std::uint32_t* n) override {
    socklen_t length = *n;
    auto r = result(::getsockopt(fd(h), level, name, v, &length));
    *n = length;
    return r;
  }
  std::int64_t address(std::int64_t h, bool peer, void* a, std::uint32_t* n) override {
    socklen_t length = *n;
    auto r = result(peer ? ::getpeername(fd(h), static_cast<sockaddr*>(a), &length)
                         : ::getsockname(fd(h), static_cast<sockaddr*>(a), &length));
    *n = length;
    return r;
  }
  std::int64_t shutdown(std::int64_t h, int how) override { return result(::shutdown(fd(h), how)); }
  std::int64_t close(std::int64_t h) override { return result(::close(fd(h))); }
  std::int64_t blocking(std::int64_t h, bool on) override {
    int flags = ::fcntl(fd(h), F_GETFL, 0);
    if (flags < 0) return -errno;
    flags = on ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK);
    return result(::fcntl(fd(h), F_SETFL, flags));
  }
  std::int64_t pending(std::int64_t h) override {
    int bytes = 0;
    auto r = result(::ioctl(fd(h), FIONREAD, &bytes));
    return r < 0 ? r : bytes;
  }
  std::int64_t poll(std::vector<PollEntry>& entries, int timeoutMs) override {
    std::vector<pollfd> all(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) all[i] = {fd(entries[i].handle), entries[i].events, 0};
    auto r = result(::poll(all.data(), all.size(), timeoutMs));
    for (std::size_t i = 0; i < entries.size(); ++i) entries[i].returned = all[i].revents;
    return r;
  }
  std::string hostName() const override {
    std::array<char, 256> name{};
    if (::gethostname(name.data(), name.size() - 1) != 0) return "localhost";
    return name.data();
  }
};

}  // namespace

std::unique_ptr<Network> network() { return std::make_unique<LinuxNetwork>(); }

}  // namespace rr3::platform
