// Files and folders, as Android's libc offers them. Every guest path goes through AndroidPaths;
// every host file through the platform. Descriptors 0, 1 and 2 are the console, sent to the log.
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <map>
#include <mutex>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// open flags of Android on ARM64 (asm-generic/fcntl.h)
constexpr std::uint32_t kWriteOnly = 01;
constexpr std::uint32_t kReadWrite = 02;
constexpr std::uint32_t kCreate = 0100;
constexpr std::uint32_t kExclusive = 0200;
constexpr std::uint32_t kTruncate = 01000;
constexpr std::uint32_t kAppend = 02000;
constexpr std::uint32_t kDirectoryFlag = 040000;

// struct stat of Android on ARM64 (asm-generic/stat.h): 128 bytes
constexpr std::size_t kStatSize = 128;
constexpr std::size_t kStatMode = 16;
constexpr std::size_t kStatLinks = 20;
constexpr std::size_t kStatUser = 24;
constexpr std::size_t kStatGroup = 28;
constexpr std::size_t kStatSizeField = 48;
constexpr std::size_t kStatBlockSize = 56;
constexpr std::size_t kStatBlocks = 64;
constexpr std::size_t kStatAccess = 72;
constexpr std::size_t kStatModify = 88;
constexpr std::size_t kStatChange = 104;
constexpr std::uint32_t kModeFolder = 040755;
constexpr std::uint32_t kModeFile = 0100644;
constexpr std::int32_t kBlockSize = 4096;
constexpr std::uint32_t kAppUserId = 10123;

// struct dirent of Android: d_ino, d_off, d_reclen, d_type, d_name[256]
constexpr std::size_t kDirentSize = 280;
constexpr std::size_t kDirentLength = 16;
constexpr std::size_t kDirentType = 18;
constexpr std::size_t kDirentName = 19;
constexpr std::size_t kNameMax = 255;
constexpr std::uint8_t kTypeFolder = 4;
constexpr std::uint8_t kTypeFile = 8;

constexpr std::int64_t kConsole = 3;  // descriptors below this are the console
constexpr std::uint64_t kFailed = static_cast<std::uint64_t>(-1);

struct OpenDirectory {
  std::vector<platform::DirectoryEntry> entries;
  std::size_t next = 0;
  std::array<std::uint8_t, kDirentSize> entry{};
};

struct State {
  std::mutex lock;
  std::map<std::int64_t, std::int64_t> handles;  // guest descriptor -> platform handle
  std::int64_t nextDescriptor = 10;
  std::map<std::uint64_t, std::unique_ptr<OpenDirectory>> directories;
};

State& state() {
  static State shared;
  return shared;
}

template <typename T>
void put(std::uint8_t* base, std::size_t offset, T value) {
  std::memcpy(base + offset, &value, sizeof(T));
}

void fail(Call& c, std::int64_t negativeErrno) {
  errno = static_cast<int>(-negativeErrno);
  c.returns(kFailed);
}

void answer(Call& c, std::int64_t result) {
  if (result < 0) {
    fail(c, result);
  } else {
    c.returns(static_cast<std::uint64_t>(result));
  }
}

void fillStat(std::uint8_t* s, const platform::FileInfo& info) {
  std::memset(s, 0, kStatSize);
  put<std::uint32_t>(s, kStatMode, info.directory ? kModeFolder : kModeFile);
  put<std::uint32_t>(s, kStatLinks, 1);
  put<std::uint32_t>(s, kStatUser, kAppUserId);
  put<std::uint32_t>(s, kStatGroup, kAppUserId);
  put<std::int64_t>(s, kStatSizeField, static_cast<std::int64_t>(info.size));
  put<std::int32_t>(s, kStatBlockSize, kBlockSize);
  put<std::int64_t>(s, kStatBlocks, static_cast<std::int64_t>((info.size + 511) / 512));
  for (auto at : {kStatAccess, kStatModify, kStatChange}) {
    put<std::int64_t>(s, at, info.modifiedSeconds);
    put<std::int64_t>(s, at + 8, info.modifiedNanoseconds);
  }
}

std::optional<std::int64_t> handleOf(std::int64_t descriptor) {
  std::lock_guard guard(state().lock);
  auto found = state().handles.find(descriptor);
  if (found == state().handles.end()) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace

void installFiles(Runtime& r, platform::Files& files, const AndroidPaths& paths,
                  const LogSink& log) {
  auto path = [&paths](Call& c, int index, bool writing) {
    return paths.host(c.text(index) != nullptr ? c.text(index) : "", writing);
  };
  auto openFile = [&files, path](Call& c, int pathIndex, std::uint32_t flags) {
    bool writing = (flags & (kWriteOnly | kReadWrite | kCreate | kTruncate | kAppend)) != 0;
    auto host = path(c, pathIndex, writing);
    if (!host) {
      fail(c, -ENOENT);
      return;
    }
    if (writing) {
      std::error_code ignored;
      std::filesystem::create_directories(host->parent_path(), ignored);
    }
    auto info = files.info(*host);
    if ((flags & kDirectoryFlag) != 0 && (!info || !info->directory)) {
      fail(c, info ? -ENOTDIR : -ENOENT);
      return;
    }
    platform::OpenMode mode;
    mode.read = (flags & kWriteOnly) == 0;
    mode.write = (flags & (kWriteOnly | kReadWrite)) != 0;
    mode.create = (flags & kCreate) != 0;
    mode.exclusive = (flags & kExclusive) != 0;
    mode.truncate = (flags & kTruncate) != 0;
    mode.append = (flags & kAppend) != 0;
    auto handle = files.open(*host, mode);
    if (handle < 0) {
      fail(c, handle);
      return;
    }
    std::lock_guard guard(state().lock);
    auto descriptor = state().nextDescriptor++;
    state().handles[descriptor] = handle;
    c.returns(static_cast<std::uint64_t>(descriptor));
  };
  r.function("open", [openFile](Call& c) { openFile(c, 0, c.u32(1)); });
  r.function("__open_2", [openFile](Call& c) { openFile(c, 0, c.u32(1)); });
  r.function("close", [&files](Call& c) {
    auto descriptor = c.i64(0);
    if (descriptor < kConsole) {
      c.returns(std::uint64_t{0});
      return;
    }
    std::int64_t handle = 0;
    {
      std::lock_guard guard(state().lock);
      auto found = state().handles.find(descriptor);
      if (found == state().handles.end()) {
        fail(c, -EBADF);
        return;
      }
      handle = found->second;
      state().handles.erase(found);
    }
    answer(c, files.close(handle));
  });
  auto readFile = [&files](Call& c) {
    if (c.i64(0) >= 0 && c.i64(0) < kConsole) {
      c.returns(std::uint64_t{0});  // the console has nothing to read
      return;
    }
    auto handle = handleOf(c.i64(0));
    if (!handle) {
      fail(c, -EBADF);
      return;
    }
    answer(c, files.read(*handle, c.pointer<void>(1), c.u64(2)));
  };
  r.function("read", readFile);
  r.function("__read_chk", [readFile](Call& c) {
    if (c.u64(2) > c.u64(3)) {
      c.stop("read would write past the end of its buffer");
      return;
    }
    readFile(c);
  });
  r.function("write", [&files, log](Call& c) {
    if (c.i64(0) >= 0 && c.i64(0) < kConsole) {
      log(c.i64(0) == 2 ? 6 : 4, c.i64(0) == 2 ? "stderr" : "stdout",
          std::string(c.text(1), c.u64(2)));
      c.returns(c.u64(2));
      return;
    }
    auto handle = handleOf(c.i64(0));
    if (!handle) {
      fail(c, -EBADF);
      return;
    }
    answer(c, files.write(*handle, c.pointer<const void>(1), c.u64(2)));
  });
  auto seekFile = [&files](Call& c) {
    auto handle = handleOf(c.i64(0));
    if (!handle) {
      fail(c, -EBADF);
      return;
    }
    auto whence = c.i32(2);
    answer(c, files.seek(*handle, c.i64(1),
                         whence == 0   ? platform::Seek::Start
                         : whence == 1 ? platform::Seek::Current
                                       : platform::Seek::End));
  };
  r.function("lseek", seekFile);
  r.function("lseek64", seekFile);
  r.function("fstat", [&files](Call& c) {
    auto handle = handleOf(c.i64(0));
    auto info = handle ? files.infoOf(*handle) : std::nullopt;
    if (!info) {
      fail(c, -EBADF);
      return;
    }
    fillStat(c.pointer<std::uint8_t>(1), *info);
    c.returns(std::uint64_t{0});
  });
  auto statPath = [&files, path](Call& c) {
    auto host = path(c, 0, false);
    auto info = host ? files.info(*host) : std::nullopt;
    if (!info) {
      fail(c, -ENOENT);
      return;
    }
    fillStat(c.pointer<std::uint8_t>(1), *info);
    c.returns(std::uint64_t{0});
  };
  r.function("stat", statPath);
  r.function("lstat", statPath);
  r.function("access", [&files, path](Call& c) {
    auto host = path(c, 0, false);
    answer(c, host && files.info(*host) ? 0 : -ENOENT);
  });
  r.function("mkdir", [&files, path](Call& c) {
    auto host = path(c, 0, true);
    if (!host) {
      fail(c, -EACCES);
      return;
    }
    std::error_code ignored;
    std::filesystem::create_directories(host->parent_path(), ignored);
    answer(c, files.makeDirectory(*host));
  });
  auto removePath = [&files, path](Call& c) {
    auto host = path(c, 0, true);
    answer(c, host ? files.remove(*host) : -ENOENT);
  };
  r.function("unlink", removePath);
  r.function("rmdir", removePath);
  r.function("remove", removePath);
  r.function("rename", [&files, path](Call& c) {
    auto from = path(c, 0, true);
    auto to = path(c, 1, true);
    answer(c, from && to ? files.rename(*from, *to) : -ENOENT);
  });
  r.function("ftruncate", [&files](Call& c) {
    auto handle = handleOf(c.i64(0));
    answer(c, handle ? files.truncate(*handle, c.u64(1)) : -EBADF);
  });
  r.function("fsync", [&files](Call& c) {
    auto handle = handleOf(c.i64(0));
    answer(c, handle ? files.sync(*handle) : -EBADF);
  });
  r.function("opendir", [&files, path](Call& c) {
    auto host = path(c, 0, false);
    auto info = host ? files.info(*host) : std::nullopt;
    if (!info || !info->directory) {
      errno = ENOENT;
      c.returns(std::uint64_t{0});  // opendir answers NULL
      return;
    }
    auto directory = std::make_unique<OpenDirectory>();
    directory->entries = files.list(*host);
    auto id = reinterpret_cast<std::uint64_t>(directory.get());
    std::lock_guard guard(state().lock);
    state().directories[id] = std::move(directory);
    c.returns(id);
  });
  r.function("readdir", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto found = state().directories.find(c.u64(0));
    if (found == state().directories.end() ||
        found->second->next >= found->second->entries.size()) {
      c.returns(std::uint64_t{0});
      return;
    }
    auto& d = *found->second;
    const auto& entry = d.entries[d.next++];
    d.entry.fill(0);
    put<std::uint16_t>(d.entry.data(), kDirentLength, static_cast<std::uint16_t>(kDirentSize));
    d.entry.at(kDirentType) = entry.directory ? kTypeFolder : kTypeFile;
    std::memcpy(d.entry.data() + kDirentName, entry.name.data(),
                std::min(entry.name.size(), kNameMax));
    c.returns(d.entry.data());
  });
  r.function("closedir", [](Call& c) {
    std::lock_guard guard(state().lock);
    state().directories.erase(c.u64(0));
    c.returns(std::uint64_t{0});
  });
  // what the game asks of files that has no effect in the profile's folders
  for (const char* name : {"chmod", "fchmod", "fchmodat", "fchown", "utimes", "utimensat"}) {
    r.function(name, [](Call& c) { c.returns(std::uint64_t{0}); });
  }
  r.function("fcntl", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("readlink", [](Call& c) { fail(c, -EINVAL); });
  r.function("link", [](Call& c) { fail(c, -EPERM); });
  r.function("symlink", [](Call& c) { fail(c, -EPERM); });
  r.function("chdir", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("getcwd", [](Call& c) {
    std::strncpy(c.pointer<char>(0), "/", c.u64(1));
    c.returns(c.u64(0));
  });
}

}  // namespace rr3::engine::libc
