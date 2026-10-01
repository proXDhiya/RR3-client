// The PC's network for the game's sockets. Addresses and options are in the Linux layout, which the
// game's (Android ARM64) layout matches. Every answer is a value of 0 or more, or a negative errno.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rr3::platform {

struct PollEntry {
  std::int64_t handle;
  std::int16_t events;
  std::int16_t returned = 0;
};

class Network {
 public:
  virtual ~Network() = default;
  virtual std::int64_t socket(int domain, int type, int protocol) = 0;
  virtual std::int64_t connect(std::int64_t handle, const void* address, std::uint32_t length) = 0;
  virtual std::int64_t bind(std::int64_t handle, const void* address, std::uint32_t length) = 0;
  virtual std::int64_t listen(std::int64_t handle, int backlog) = 0;
  virtual std::int64_t accept(std::int64_t handle, void* address, std::uint32_t* length) = 0;
  virtual std::int64_t send(std::int64_t handle, const void* data, std::uint64_t bytes, int flags,
                            const void* to, std::uint32_t toLength) = 0;
  virtual std::int64_t receive(std::int64_t handle, void* data, std::uint64_t bytes, int flags,
                               void* from, std::uint32_t* fromLength) = 0;
  virtual std::int64_t setOption(std::int64_t handle, int level, int name, const void* value,
                                 std::uint32_t length) = 0;
  virtual std::int64_t option(std::int64_t handle, int level, int name, void* value,
                              std::uint32_t* length) = 0;
  // the socket's own address (peer false) or the other end's
  virtual std::int64_t address(std::int64_t handle, bool peer, void* address,
                               std::uint32_t* length) = 0;
  virtual std::int64_t shutdown(std::int64_t handle, int how) = 0;
  virtual std::int64_t close(std::int64_t handle) = 0;
  virtual std::int64_t blocking(std::int64_t handle, bool on) = 0;
  virtual std::int64_t pending(std::int64_t handle) = 0;  // bytes ready to read
  // wait for the entries' events, at most timeout milliseconds (-1: no limit)
  virtual std::int64_t poll(std::vector<PollEntry>& entries, int timeoutMs) = 0;
  virtual std::string hostName() const = 0;
};

std::unique_ptr<Network> network();

}  // namespace rr3::platform
