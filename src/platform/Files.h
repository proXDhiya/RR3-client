// Files and folders of the host. Errors are negative errno numbers of Linux and Android
// (-2 no such file), which every implementation answers, whatever its system's own numbers are.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace rr3::platform {

struct OpenMode {
  bool read = true;
  bool write = false;
  bool create = false;
  bool truncate = false;
  bool append = false;
  bool exclusive = false;
};

struct FileInfo {
  bool directory = false;
  std::uint64_t size = 0;
  std::int64_t modifiedSeconds = 0;
  std::int64_t modifiedNanoseconds = 0;
};

struct DirectoryEntry {
  std::string name;
  bool directory = false;
};

enum class Seek : std::uint8_t { Start, Current, End };

class Files {
 public:
  virtual ~Files() = default;
  // a handle (0 or more) or a negative errno
  virtual std::int64_t open(const std::filesystem::path& path, OpenMode mode) = 0;
  virtual std::int64_t read(std::int64_t handle, void* buffer, std::uint64_t bytes) = 0;
  virtual std::int64_t write(std::int64_t handle, const void* buffer, std::uint64_t bytes) = 0;
  virtual std::int64_t seek(std::int64_t handle, std::int64_t offset, Seek from) = 0;
  virtual std::int64_t close(std::int64_t handle) = 0;
  virtual std::int64_t truncate(std::int64_t handle, std::uint64_t size) = 0;
  virtual std::int64_t sync(std::int64_t handle) = 0;
  virtual std::optional<FileInfo> info(const std::filesystem::path& path) const = 0;
  virtual std::optional<FileInfo> infoOf(std::int64_t handle) const = 0;
  virtual std::int64_t makeDirectory(const std::filesystem::path& path) = 0;
  virtual std::int64_t remove(const std::filesystem::path& path) = 0;
  virtual std::int64_t rename(const std::filesystem::path& from,
                              const std::filesystem::path& to) = 0;
  virtual std::vector<DirectoryEntry> list(const std::filesystem::path& path) const = 0;
};

std::unique_ptr<Files> files();

}  // namespace rr3::platform
