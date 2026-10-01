#include "engine/runtime/libc/Descriptors.h"

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <string>

namespace rr3::engine::libc {
namespace {

constexpr int kAndroidInfo = 4;
constexpr int kAndroidError = 6;

}  // namespace

std::optional<Descriptors::PipeEnd> Descriptors::pipeEnd(std::int64_t descriptor) const {
  std::lock_guard guard(lock_);
  auto found = pipes_.find(descriptor);
  if (found == pipes_.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::pair<std::int64_t, std::int64_t> Descriptors::pipe() {
  auto shared = std::make_shared<Pipe>();
  std::lock_guard guard(lock_);
  auto reader = next_++;
  auto writer = next_++;
  pipes_[reader] = {shared, false};
  pipes_[writer] = {shared, true};
  return {reader, writer};
}

std::int64_t Descriptors::addSocket(std::int64_t handle) {
  std::lock_guard guard(lock_);
  auto descriptor = next_++;
  sockets_[descriptor] = handle;
  return descriptor;
}

std::optional<std::int64_t> Descriptors::socket(std::int64_t descriptor) const {
  std::lock_guard guard(lock_);
  auto found = sockets_.find(descriptor);
  if (found == sockets_.end()) return std::nullopt;
  return found->second;
}

std::optional<std::int64_t> Descriptors::handle(std::int64_t descriptor) const {
  std::lock_guard guard(lock_);
  auto found = handles_.find(descriptor);
  if (found == handles_.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::int64_t Descriptors::open(const char* guestPath, std::uint32_t flags) {
  bool writing = (flags & (kWriteOnly | kReadWrite | kCreate | kTruncate | kAppend)) != 0;
  auto host = paths_.host(guestPath != nullptr ? guestPath : "", writing);
  if (!host) {
    return -ENOENT;
  }
  if (writing) {
    std::error_code ignored;
    std::filesystem::create_directories(host->parent_path(), ignored);
  }
  auto existing = files_.info(*host);
  if ((flags & kDirectory) != 0 && (!existing || !existing->directory)) {
    return existing ? -ENOTDIR : -ENOENT;
  }
  platform::OpenMode mode;
  mode.read = (flags & kWriteOnly) == 0;
  mode.write = (flags & (kWriteOnly | kReadWrite)) != 0;
  mode.create = (flags & kCreate) != 0;
  mode.exclusive = (flags & kExclusive) != 0;
  mode.truncate = (flags & kTruncate) != 0;
  mode.append = (flags & kAppend) != 0;
  auto opened = files_.open(*host, mode);
  if (opened < 0) {
    return opened;
  }
  std::lock_guard guard(lock_);
  auto descriptor = next_++;
  handles_[descriptor] = opened;
  return descriptor;
}

std::int64_t Descriptors::read(std::int64_t descriptor, void* buffer, std::uint64_t bytes) {
  if (descriptor >= 0 && descriptor < kConsole) {
    return 0;
  }
  if (auto s = socket(descriptor)) {
    return network_->receive(*s, buffer, bytes, 0, nullptr, nullptr);
  }
  if (auto end = pipeEnd(descriptor)) {
    if (end->writer) {
      return -EBADF;
    }
    auto& p = *end->pipe;
    std::unique_lock guard(p.lock);
    p.changed.wait(guard, [&p] { return !p.bytes.empty() || !p.writerOpen; });
    auto n = std::min<std::uint64_t>(bytes, p.bytes.size());
    std::copy_n(p.bytes.begin(), n, static_cast<std::uint8_t*>(buffer));
    p.bytes.erase(p.bytes.begin(), p.bytes.begin() + static_cast<std::ptrdiff_t>(n));
    return static_cast<std::int64_t>(n);
  }
  auto h = handle(descriptor);
  return h ? files_.read(*h, buffer, bytes) : -EBADF;
}

std::int64_t Descriptors::write(std::int64_t descriptor, const void* buffer, std::uint64_t bytes) {
  if (descriptor >= 0 && descriptor < kConsole) {
    std::string text(static_cast<const char*>(buffer), bytes);
    while (!text.empty() && text.back() == '\n') {
      text.pop_back();
    }
    if (!text.empty()) {
      log_(descriptor == 2 ? kAndroidError : kAndroidInfo, descriptor == 2 ? "stderr" : "stdout",
           text);
    }
    return static_cast<std::int64_t>(bytes);
  }
  if (auto s = socket(descriptor)) {
    return network_->send(*s, buffer, bytes, 0, nullptr, 0);
  }
  if (auto end = pipeEnd(descriptor)) {
    if (!end->writer) {
      return -EBADF;
    }
    auto& p = *end->pipe;
    std::lock_guard guard(p.lock);
    if (!p.readerOpen) {
      return -EPIPE;
    }
    const auto* data = static_cast<const std::uint8_t*>(buffer);
    p.bytes.insert(p.bytes.end(), data, data + bytes);
    p.changed.notify_all();
    return static_cast<std::int64_t>(bytes);
  }
  auto h = handle(descriptor);
  return h ? files_.write(*h, buffer, bytes) : -EBADF;
}

std::int64_t Descriptors::seek(std::int64_t descriptor, std::int64_t offset, int whence) {
  auto h = handle(descriptor);
  if (!h) {
    return -EBADF;
  }
  auto from = whence == 0   ? platform::Seek::Start
              : whence == 1 ? platform::Seek::Current
                            : platform::Seek::End;
  return files_.seek(*h, offset, from);
}

std::int64_t Descriptors::close(std::int64_t descriptor) {
  if (descriptor >= 0 && descriptor < kConsole) {
    return 0;
  }
  std::int64_t h = 0;
  {
    std::lock_guard guard(lock_);
    auto pipe = pipes_.find(descriptor);
    if (pipe != pipes_.end()) {
      auto end = pipe->second;
      pipes_.erase(pipe);
      std::lock_guard pipeGuard(end.pipe->lock);
      (end.writer ? end.pipe->writerOpen : end.pipe->readerOpen) = false;
      end.pipe->changed.notify_all();
      return 0;
    }
    auto sock = sockets_.find(descriptor);
    if (sock != sockets_.end()) {
      h = sock->second;
      sockets_.erase(sock);
      return network_->close(h);
    }
    auto found = handles_.find(descriptor);
    if (found == handles_.end()) {
      return -EBADF;
    }
    h = found->second;
    handles_.erase(found);
  }
  return files_.close(h);
}

std::optional<platform::FileInfo> Descriptors::info(std::int64_t descriptor) const {
  auto h = handle(descriptor);
  return h ? files_.infoOf(*h) : std::nullopt;
}

std::int64_t Descriptors::truncate(std::int64_t descriptor, std::uint64_t size) {
  auto h = handle(descriptor);
  return h ? files_.truncate(*h, size) : -EBADF;
}

std::int64_t Descriptors::sync(std::int64_t descriptor) {
  auto h = handle(descriptor);
  return h ? files_.sync(*h) : -EBADF;
}

}  // namespace rr3::engine::libc
