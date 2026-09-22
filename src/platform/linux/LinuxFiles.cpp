// Linux files: POSIX calls, whose errno numbers are Android's too.
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

#include "platform/Files.h"

namespace rr3::platform {
namespace {

std::int64_t result(std::int64_t value) { return value < 0 ? -errno : value; }

FileInfo infoFrom(const struct stat& s) {
  FileInfo info;
  info.directory = S_ISDIR(s.st_mode);
  info.size = static_cast<std::uint64_t>(s.st_size);
  info.modifiedSeconds = s.st_mtim.tv_sec;
  info.modifiedNanoseconds = s.st_mtim.tv_nsec;
  return info;
}

class LinuxFiles final : public Files {
 public:
  std::int64_t open(const std::filesystem::path& path, OpenMode mode) override {
    int flags = mode.read && mode.write ? O_RDWR : mode.write ? O_WRONLY : O_RDONLY;
    flags |= mode.create ? O_CREAT : 0;
    flags |= mode.truncate ? O_TRUNC : 0;
    flags |= mode.append ? O_APPEND : 0;
    flags |= mode.exclusive ? O_EXCL : 0;
    constexpr mode_t kReadWrite = 0644;
    return result(::open(path.c_str(), flags | O_CLOEXEC,
                         kReadWrite));  // NOLINT(cppcoreguidelines-pro-type-vararg)
  }
  std::int64_t read(std::int64_t handle, void* buffer, std::uint64_t bytes) override {
    return result(::read(static_cast<int>(handle), buffer, bytes));
  }
  std::int64_t write(std::int64_t handle, const void* buffer, std::uint64_t bytes) override {
    return result(::write(static_cast<int>(handle), buffer, bytes));
  }
  std::int64_t seek(std::int64_t handle, std::int64_t offset, Seek from) override {
    int whence = from == Seek::Start ? SEEK_SET : from == Seek::Current ? SEEK_CUR : SEEK_END;
    return result(::lseek(static_cast<int>(handle), offset, whence));
  }
  std::int64_t close(std::int64_t handle) override {
    return result(::close(static_cast<int>(handle)));
  }
  std::int64_t truncate(std::int64_t handle, std::uint64_t size) override {
    return result(::ftruncate(static_cast<int>(handle), static_cast<off_t>(size)));
  }
  std::int64_t sync(std::int64_t handle) override {
    return result(::fsync(static_cast<int>(handle)));
  }
  std::optional<FileInfo> info(const std::filesystem::path& path) const override {
    struct stat s {};
    if (::stat(path.c_str(), &s) != 0) {
      return std::nullopt;
    }
    return infoFrom(s);
  }
  std::optional<FileInfo> infoOf(std::int64_t handle) const override {
    struct stat s {};
    if (::fstat(static_cast<int>(handle), &s) != 0) {
      return std::nullopt;
    }
    return infoFrom(s);
  }
  std::int64_t makeDirectory(const std::filesystem::path& path) override {
    constexpr mode_t kFolder = 0755;
    return result(::mkdir(path.c_str(), kFolder));
  }
  std::int64_t remove(const std::filesystem::path& path) override {
    return result(std::remove(path.c_str()));
  }
  std::int64_t rename(const std::filesystem::path& from, const std::filesystem::path& to) override {
    return result(std::rename(from.c_str(), to.c_str()));
  }
  std::vector<DirectoryEntry> list(const std::filesystem::path& path) const override {
    std::vector<DirectoryEntry> entries;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(path, error)) {
      entries.push_back({entry.path().filename().string(), entry.is_directory(error)});
    }
    return entries;
  }
};

}  // namespace

std::unique_ptr<Files> files() { return std::make_unique<LinuxFiles>(); }

}  // namespace rr3::platform
