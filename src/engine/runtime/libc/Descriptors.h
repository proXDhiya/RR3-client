// The guest's file descriptors: what open, read, write and seek do, shared by the descriptor
// functions and stdio. Every answer is a value of 0 or more, or a negative errno.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "engine/runtime/AndroidPaths.h"
#include "engine/runtime/libc/Families.h"
#include "platform/Files.h"
#include "platform/Network.h"

namespace rr3::engine::libc {

class Descriptors {
 public:
  Descriptors(platform::Files& files, const AndroidPaths& paths, LogSink log)
      : files_(files), paths_(paths), log_(std::move(log)) {}

  // open flags of Android on ARM64
  static constexpr std::uint32_t kWriteOnly = 01;
  static constexpr std::uint32_t kReadWrite = 02;
  static constexpr std::uint32_t kCreate = 0100;
  static constexpr std::uint32_t kExclusive = 0200;
  static constexpr std::uint32_t kTruncate = 01000;
  static constexpr std::uint32_t kAppend = 02000;
  static constexpr std::uint32_t kDirectory = 040000;
  // descriptors below this are the console: 0 has nothing to read, 1 and 2 go to the log
  static constexpr std::int64_t kConsole = 3;

  std::int64_t open(const char* guestPath, std::uint32_t flags);
  std::int64_t read(std::int64_t descriptor, void* buffer, std::uint64_t bytes);
  std::int64_t write(std::int64_t descriptor, const void* buffer, std::uint64_t bytes);
  std::int64_t seek(std::int64_t descriptor, std::int64_t offset, int whence);
  std::int64_t close(std::int64_t descriptor);
  std::optional<platform::FileInfo> info(std::int64_t descriptor) const;
  std::int64_t truncate(std::int64_t descriptor, std::uint64_t size);
  std::int64_t sync(std::int64_t descriptor);

  // A pipe in memory: [read end, write end], or a negative errno.
  std::pair<std::int64_t, std::int64_t> pipe();

  // the game's sockets: a socket of the PC's network, given a descriptor of the game
  void network(platform::Network* network) { network_ = network; }
  platform::Network* network() const { return network_; }
  std::int64_t addSocket(std::int64_t handle);
  std::optional<std::int64_t> socket(std::int64_t descriptor) const;

  platform::Files& files() { return files_; }
  const AndroidPaths& paths() const { return paths_; }

 private:
  std::optional<std::int64_t> handle(std::int64_t descriptor) const;

  platform::Files& files_;
  const AndroidPaths& paths_;
  LogSink log_;
  mutable std::mutex lock_;
  std::map<std::int64_t, std::int64_t> handles_;  // guest descriptor -> platform handle
  std::int64_t next_ = 10;

  struct Pipe {
    std::mutex lock;
    std::condition_variable changed;
    std::deque<std::uint8_t> bytes;
    bool writerOpen = true;
    bool readerOpen = true;
  };
  struct PipeEnd {
    std::shared_ptr<Pipe> pipe;
    bool writer;
  };
  std::optional<PipeEnd> pipeEnd(std::int64_t descriptor) const;
  std::map<std::int64_t, PipeEnd> pipes_;
  platform::Network* network_ = nullptr;
  std::map<std::int64_t, std::int64_t> sockets_;  // guest descriptor -> network handle
};

}  // namespace rr3::engine::libc
